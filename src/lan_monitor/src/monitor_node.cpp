#include <algorithm>
#include <chrono>
#include <exception>
#include <utility>

#include "ament_index_cpp/get_package_share_directory.hpp"
#include "lan_monitor/monitor_node.hpp"
#include "lan_monitor/msg/topic_summary.hpp"
#include "lan_monitor/snapshot_http_server_factory.hpp"
#include "lan_monitor/snapshot_json_serializer.hpp"
#include "rclcpp/node_interfaces/node_graph_interface.hpp"
#include "rmw/qos_profiles.h"

namespace lan_monitor
{

namespace
{

double sanitize_rate(double rate_hz)
{
  // Defensive clamp: invalid or negative user input falls back to 1 Hz.
  if (rate_hz <= 0.0) {
    return 1.0;
  }
  return rate_hz;
}

std::string default_web_root()
{
  try {
    // Resolve installed UI assets at runtime so launchers don't need hardcoded paths.
    return ament_index_cpp::get_package_share_directory("lan_monitor") + "/webui";
  } catch (const std::exception &) {
    return "";
  }
}

}  // namespace

MonitorNode::MonitorNode(const rclcpp::NodeOptions & options, bool start_timer)
: rclcpp::Node("lan_monitor", options)
{
  // Keep parameters explicit so CLI overrides are discoverable via `ros2 param`.
  // declare_parameter<T>() registers defaults and returns the active value.
  poll_rate_hz_ = sanitize_rate(this->declare_parameter<double>("poll_rate_hz", 1.0));
  snapshot_topic_ = this->declare_parameter<std::string>("snapshot_topic", "/lan_monitor/snapshot");
  emit_json_ = this->declare_parameter<bool>("emit_json", false);
  json_topic_ = this->declare_parameter<std::string>("json_topic", "/lan_monitor/snapshot_json");

  enable_http_bridge_ = this->declare_parameter<bool>("enable_http_bridge", false);
  http_bind_address_ = this->declare_parameter<std::string>("http_bind_address", "127.0.0.1");
  http_port_parameter_ = this->declare_parameter<int64_t>("http_port", 8080);
  http_server_backend_ = this->declare_parameter<std::string>("http_server_backend", "socket");
  snapshot_http_path_ = this->declare_parameter<std::string>("http_snapshot_path", "/api/snapshot");
  web_root_ = this->declare_parameter<std::string>("web_root", default_web_root());

  // create_publisher() allocates DDS writer endpoints for typed snapshots.
  snapshot_pub_ = this->create_publisher<lan_monitor::msg::NetworkSnapshot>(
    snapshot_topic_, rclcpp::SystemDefaultsQoS());
  RCLCPP_INFO(
    this->get_logger(),
    "Starting snapshot publisher on topic '%s' at %.3f Hz",
    snapshot_topic_.c_str(), poll_rate_hz_);

  if (emit_json_) {
    // Optional JSON mirror topic keeps Web tooling decoupled from custom ROS msgs.
    json_pub_ = this->create_publisher<std_msgs::msg::String>(
      json_topic_, rclcpp::SystemDefaultsQoS());
    RCLCPP_INFO(
      this->get_logger(),
      "Starting JSON publisher on topic '%s'",
      json_topic_.c_str());
  }

  // Initialize cache with an empty snapshot so HTTP always returns valid JSON.
  update_latest_snapshot(latest_snapshot_);

  if (start_timer) {
    // Convert Hz to wall-timer period; clamp to avoid zero/negative durations.
    auto period = std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::duration<double>(1.0 / poll_rate_hz_));
    if (period.count() <= 0) {
      period = std::chrono::milliseconds(1);
    }
    // create_wall_timer() schedules periodic callback execution on the executor thread.
    timer_ = this->create_wall_timer(period, [this]() {
        publish_snapshot();
      });
  }

  if (enable_http_bridge_) {
    RCLCPP_INFO(
      this->get_logger(),
      "Starting HTTP server (backend=%s) on %s:%ld, snapshot path '%s'",
      http_server_backend_.c_str(),
      http_bind_address_.c_str(),
      http_port_parameter_,
      snapshot_http_path_.c_str());
    SnapshotHttpServerOptions options;
    options.bind_address = http_bind_address_;
    options.port = http_port_parameter_;
    options.snapshot_path = snapshot_http_path_;
    options.web_root = web_root_;
    http_server_ = make_snapshot_http_server(
      http_server_backend_,
      this->get_logger(),
      std::move(options),
      [this]() {
        return latest_snapshot_json_locked();
      });
    if (!http_server_->start()) {
      RCLCPP_ERROR(this->get_logger(), "Failed to start HTTP server backend '%s'", http_server_backend_.c_str());
    }
  }
}

MonitorNode::~MonitorNode() = default;

lan_monitor::msg::NetworkSnapshot MonitorNode::collect_snapshot()
{
  // This function is the single source of truth for graph -> snapshot extraction.
  lan_monitor::msg::NetworkSnapshot snapshot;
  // get_clock()->now() captures current ROS time (sim time aware when enabled).
  snapshot.stamp = this->get_clock()->now();

  try {
    // Build a graph snapshot from endpoint discovery APIs in one pass.
    // get_node_names() returns currently discovered node names from the graph cache.
    snapshot.node_names = this->get_node_graph_interface()->get_node_names();
    const auto topic_names_and_types =
      // get_topic_names_and_types() returns all topics plus declared ROS types.
      this->get_node_graph_interface()->get_topic_names_and_types();

    for (const auto & entry : topic_names_and_types) {
      lan_monitor::msg::TopicSummary summary;
      summary.name = entry.first;
      if (!entry.second.empty()) {
        summary.type = entry.second.front();
      }

      // get_publishers_info_by_topic() exposes endpoint metadata for publisher side.
      const auto pubs = this->get_publishers_info_by_topic(entry.first);
      for (const auto & info : pubs) {
        summary.publishers.push_back(format_endpoint_name(info));
      }

      // get_subscriptions_info_by_topic() mirrors subscriber endpoint metadata.
      const auto subs = this->get_subscriptions_info_by_topic(entry.first);
      for (const auto & info : subs) {
        summary.subscribers.push_back(format_endpoint_name(info));
      }

      // Use first endpoint QoS as a quick visual hint for the UI (best effort vs reliable).
      if (!pubs.empty()) {
        // qos_profile().get_rmw_qos_profile() exposes transport-level QoS enums.
        const auto rmw_qos = pubs.front().qos_profile().get_rmw_qos_profile();
        summary.reliability = reliability_to_string(rmw_qos.reliability);
        summary.durability = durability_to_string(rmw_qos.durability);
      } else if (!subs.empty()) {
        const auto rmw_qos = subs.front().qos_profile().get_rmw_qos_profile();
        summary.reliability = reliability_to_string(rmw_qos.reliability);
        summary.durability = durability_to_string(rmw_qos.durability);
      }

      snapshot.topics.push_back(summary);
    }
  } catch (const rclcpp::exceptions::RCLError & ex) {
    // WARN_THROTTLE limits repeated log spam if discovery is temporarily unavailable.
    RCLCPP_WARN_THROTTLE(
      this->get_logger(), *this->get_clock(), 5000,
      "Failed to collect graph snapshot: %s", ex.what());
  }

  // Cache result for service/debug/test/HTTP consumers.
  update_latest_snapshot(snapshot);
  return snapshot;
}

lan_monitor::msg::NetworkSnapshot MonitorNode::latest_snapshot() const
{
  // lock_guard acquires mutex until scope exit to make snapshot read thread-safe.
  std::lock_guard<std::mutex> lock(snapshot_mutex_);
  return latest_snapshot_;
}

void MonitorNode::set_latest_snapshot_for_test(const lan_monitor::msg::NetworkSnapshot & snapshot)
{
  update_latest_snapshot(snapshot);
}

int MonitorNode::http_port() const
{
  if (!http_server_) {
    return 0;
  }
  return http_server_->bound_port();
}

void MonitorNode::publish_snapshot()
{
  // 1) Harvest current graph.
  auto snapshot = collect_snapshot();
  // 2) Publish typed message for ROS-native consumers.
  snapshot_pub_->publish(snapshot);

  if (emit_json_ && json_pub_) {
    // 3) Optionally publish JSON mirror for tools that prefer text payloads.
    std_msgs::msg::String json_msg;
    json_msg.data = SnapshotJsonSerializer::to_json(snapshot);
    json_pub_->publish(json_msg);
  }

  RCLCPP_INFO(
    this->get_logger(), "Snapshot: %zu nodes, %zu topics",
    snapshot.node_names.size(), snapshot.topics.size());
}

void MonitorNode::update_latest_snapshot(const lan_monitor::msg::NetworkSnapshot & snapshot)
{
  // Keep typed + JSON cache updates in one critical section for consistency.
  std::lock_guard<std::mutex> lock(snapshot_mutex_);
  latest_snapshot_ = snapshot;
  latest_snapshot_json_ = SnapshotJsonSerializer::to_json(snapshot);
}

std::string MonitorNode::latest_snapshot_json_locked() const
{
  std::lock_guard<std::mutex> lock(snapshot_mutex_);
  // Returning cached JSON avoids re-serializing per HTTP request.
  return latest_snapshot_json_;
}

std::string MonitorNode::reliability_to_string(rmw_qos_reliability_policy_t policy)
{
  // Map middleware enum to stable string values expected by the UI.
  switch (policy) {
    case RMW_QOS_POLICY_RELIABILITY_RELIABLE:
      return "reliable";
    case RMW_QOS_POLICY_RELIABILITY_BEST_EFFORT:
      return "best_effort";
    default:
      break;
  }
  return "unknown";
}

std::string MonitorNode::durability_to_string(rmw_qos_durability_policy_t policy)
{
  // Map middleware enum to stable string values expected by the UI.
  switch (policy) {
    case RMW_QOS_POLICY_DURABILITY_TRANSIENT_LOCAL:
      return "transient_local";
    case RMW_QOS_POLICY_DURABILITY_VOLATILE:
      return "volatile";
    default:
      break;
  }
  return "unknown";
}

std::string MonitorNode::format_endpoint_name(const rclcpp::TopicEndpointInfo & info)
{
  // Normalize "namespace + name" for simple UI labels and comparisons.
  std::string ns = info.node_namespace();
  if (ns.empty() || ns == "/") {
    return "/" + info.node_name();
  }
  if (ns.back() == '/') {
    return ns + info.node_name();
  }
  return ns + "/" + info.node_name();
}

}  // namespace lan_monitor
