#include <algorithm>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <utility>

#include "lan_monitor/monitor_node.hpp"
#include "lan_monitor/msg/topic_summary.hpp"
#include "rmw/qos_profiles.h"
#include "rclcpp/node_interfaces/node_graph_interface.hpp"

namespace lan_monitor
{

namespace
{

double sanitize_rate(double rate_hz)
{
  if (rate_hz <= 0.0) {
    return 1.0;
  }
  return rate_hz;
}

}  // namespace

MonitorNode::MonitorNode(const rclcpp::NodeOptions & options, bool start_timer)
: rclcpp::Node("lan_monitor", options)
{
  poll_rate_hz_ = sanitize_rate(this->declare_parameter<double>("poll_rate_hz", 1.0));
  snapshot_topic_ = this->declare_parameter<std::string>("snapshot_topic", "/lan_monitor/snapshot");
  emit_json_ = this->declare_parameter<bool>("emit_json", false);
  json_topic_ = this->declare_parameter<std::string>("json_topic", "/lan_monitor/snapshot_json");

  snapshot_pub_ = this->create_publisher<lan_monitor::msg::NetworkSnapshot>(
    snapshot_topic_, rclcpp::SystemDefaultsQoS());
  if (emit_json_) {
    json_pub_ = this->create_publisher<std_msgs::msg::String>(
      json_topic_, rclcpp::SystemDefaultsQoS());
  }

  if (start_timer) {
    auto period = std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::duration<double>(1.0 / poll_rate_hz_));
    if (period.count() <= 0) {
      period = std::chrono::milliseconds(1);
    }
    timer_ = this->create_wall_timer(period, [this]() {
        publish_snapshot();
      });
  }
}

lan_monitor::msg::NetworkSnapshot MonitorNode::collect_snapshot()
{
  lan_monitor::msg::NetworkSnapshot snapshot;
  snapshot.stamp = this->get_clock()->now();

  try {
    snapshot.node_names = this->get_node_graph_interface()->get_node_names();
    const auto topic_names_and_types =
      this->get_node_graph_interface()->get_topic_names_and_types();

    for (const auto & entry : topic_names_and_types) {
      lan_monitor::msg::TopicSummary summary;
      summary.name = entry.first;
      if (!entry.second.empty()) {
        summary.type = entry.second.front();
      }

      const auto pubs = this->get_publishers_info_by_topic(entry.first);
      for (const auto & info : pubs) {
        summary.publishers.push_back(format_endpoint_name(info));
      }

      const auto subs = this->get_subscriptions_info_by_topic(entry.first);
      for (const auto & info : subs) {
        summary.subscribers.push_back(format_endpoint_name(info));
      }

      if (!pubs.empty()) {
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
    RCLCPP_WARN_THROTTLE(
      this->get_logger(), *this->get_clock(), 5000,
      "Failed to collect graph snapshot: %s", ex.what());
  }

  latest_snapshot_ = snapshot;
  return snapshot;
}

lan_monitor::msg::NetworkSnapshot MonitorNode::latest_snapshot() const
{
  return latest_snapshot_;
}

void MonitorNode::publish_snapshot()
{
  auto snapshot = collect_snapshot();
  snapshot_pub_->publish(snapshot);

  if (emit_json_ && json_pub_) {
    std_msgs::msg::String json_msg;
    json_msg.data = snapshot_to_json(snapshot);
    json_pub_->publish(json_msg);
  }

  RCLCPP_INFO(
    this->get_logger(), "Snapshot: %zu nodes, %zu topics",
    snapshot.node_names.size(), snapshot.topics.size());
}

std::string MonitorNode::snapshot_to_json(const lan_monitor::msg::NetworkSnapshot & snapshot) const
{
  std::ostringstream oss;
  oss << "{";
  const double stamp_seconds = snapshot.stamp.sec +
    static_cast<double>(snapshot.stamp.nanosec) * 1e-9;
  oss << "\"stamp\":" << std::fixed << std::setprecision(6) << stamp_seconds << ",";

  oss << "\"nodes\":[";
  for (size_t i = 0; i < snapshot.node_names.size(); ++i) {
    if (i > 0) {
      oss << ",";
    }
    oss << "\"" << json_escape(snapshot.node_names[i]) << "\"";
  }
  oss << "],";

  oss << "\"topics\":[";
  for (size_t i = 0; i < snapshot.topics.size(); ++i) {
    const auto & topic = snapshot.topics[i];
    if (i > 0) {
      oss << ",";
    }
    oss << "{";
    oss << "\"name\":\"" << json_escape(topic.name) << "\",";
    oss << "\"type\":\"" << json_escape(topic.type) << "\",";
    oss << "\"reliability\":\"" << json_escape(topic.reliability) << "\",";
    oss << "\"durability\":\"" << json_escape(topic.durability) << "\",";

    oss << "\"publishers\":[";
    for (size_t j = 0; j < topic.publishers.size(); ++j) {
      if (j > 0) {
        oss << ",";
      }
      oss << "\"" << json_escape(topic.publishers[j]) << "\"";
    }
    oss << "],";

    oss << "\"subscribers\":[";
    for (size_t j = 0; j < topic.subscribers.size(); ++j) {
      if (j > 0) {
        oss << ",";
      }
      oss << "\"" << json_escape(topic.subscribers[j]) << "\"";
    }
    oss << "]";

    oss << "}";
  }
  oss << "]";
  oss << "}";
  return oss.str();
}

std::string MonitorNode::reliability_to_string(rmw_qos_reliability_policy_t policy)
{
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
  std::string ns = info.node_namespace();
  if (ns.empty() || ns == "/") {
    return "/" + info.node_name();
  }
  if (ns.back() == '/') {
    return ns + info.node_name();
  }
  return ns + "/" + info.node_name();
}

std::string MonitorNode::json_escape(const std::string & input)
{
  std::ostringstream oss;
  for (const auto ch : input) {
    switch (ch) {
      case '"':
        oss << "\\\"";
        break;
      case '\\':
        oss << "\\\\";
        break;
      case '\b':
        oss << "\\b";
        break;
      case '\f':
        oss << "\\f";
        break;
      case '\n':
        oss << "\\n";
        break;
      case '\r':
        oss << "\\r";
        break;
      case '\t':
        oss << "\\t";
        break;
      default:
        if (static_cast<unsigned char>(ch) < 0x20) {
          oss << "\\u"
              << std::hex << std::setw(4) << std::setfill('0')
              << static_cast<int>(static_cast<unsigned char>(ch));
        } else {
          oss << ch;
        }
    }
  }
  return oss.str();
}

}  // namespace lan_monitor
