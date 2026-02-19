#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <utility>

#include "ament_index_cpp/get_package_share_directory.hpp"
#include "lan_monitor/monitor_node.hpp"
#include "lan_monitor/msg/topic_summary.hpp"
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

bool write_all(int fd, const std::string & data)
{
  // send(2) may write fewer bytes than requested, so loop until fully flushed.
  size_t offset = 0;
  while (offset < data.size()) {
    const auto sent = ::send(fd, data.data() + offset, data.size() - offset, 0);
    if (sent <= 0) {
      return false;
    }
    offset += static_cast<size_t>(sent);
  }
  return true;
}

std::string extension_content_type(const std::string & path)
{
  // Minimal MIME mapping for static files served by the embedded HTTP bridge.
  if (path.ends_with(".html")) {
    return "text/html; charset=utf-8";
  }
  if (path.ends_with(".css")) {
    return "text/css; charset=utf-8";
  }
  if (path.ends_with(".js")) {
    return "application/javascript; charset=utf-8";
  }
  if (path.ends_with(".json")) {
    return "application/json; charset=utf-8";
  }
  return "text/plain; charset=utf-8";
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
  snapshot_http_path_ = this->declare_parameter<std::string>("http_snapshot_path", "/api/snapshot");
  web_root_ = this->declare_parameter<std::string>("web_root", default_web_root());

  // create_publisher() allocates DDS writer endpoints for typed snapshots.
  snapshot_pub_ = this->create_publisher<lan_monitor::msg::NetworkSnapshot>(
    snapshot_topic_, rclcpp::SystemDefaultsQoS());
  if (emit_json_) {
    // Optional JSON mirror topic keeps Web tooling decoupled from custom ROS msgs.
    json_pub_ = this->create_publisher<std_msgs::msg::String>(
      json_topic_, rclcpp::SystemDefaultsQoS());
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
    maybe_start_http_bridge();
  }
}

MonitorNode::~MonitorNode()
{
  // Ensure background socket thread is stopped before node destruction continues.
  stop_http_bridge();
}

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
  // atomic load allows lock-free read from tests/UI helpers.
  return http_bound_port_.load();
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
    json_msg.data = snapshot_to_json(snapshot);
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
  latest_snapshot_json_ = snapshot_to_json(snapshot);
}

std::string MonitorNode::latest_snapshot_json_locked() const
{
  std::lock_guard<std::mutex> lock(snapshot_mutex_);
  // Returning cached JSON avoids re-serializing per HTTP request.
  return latest_snapshot_json_;
}

std::string MonitorNode::snapshot_to_json(const lan_monitor::msg::NetworkSnapshot & snapshot) const
{
  // Manual JSON assembly avoids adding a heavyweight JSON dependency in this phase.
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

std::string MonitorNode::json_escape(const std::string & input)
{
  // Escape characters that would break JSON string syntax.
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

void MonitorNode::maybe_start_http_bridge()
{
  // Idempotent start: do nothing if server thread already exists.
  if (http_bridge_thread_.joinable()) {
    return;
  }

  if (http_port_parameter_ < 0 || http_port_parameter_ > 65535) {
    RCLCPP_ERROR(this->get_logger(), "Invalid http_port=%ld", http_port_parameter_);
    return;
  }

  const int server_fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (server_fd < 0) {
    RCLCPP_ERROR(this->get_logger(), "Failed to create HTTP socket: %s", std::strerror(errno));
    return;
  }

  int enable = 1;
  // setsockopt(SO_REUSEADDR) allows quick restart after process relaunch.
  if (::setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable)) != 0) {
    RCLCPP_WARN(this->get_logger(), "SO_REUSEADDR failed: %s", std::strerror(errno));
  }

  sockaddr_in address{};
  address.sin_family = AF_INET;
  // htons converts host-endian port to network byte order.
  address.sin_port = htons(static_cast<uint16_t>(http_port_parameter_));
  // inet_pton parses dotted IPv4 text into binary sockaddr representation.
  if (::inet_pton(AF_INET, http_bind_address_.c_str(), &address.sin_addr) != 1) {
    RCLCPP_ERROR(this->get_logger(), "Invalid http_bind_address: %s", http_bind_address_.c_str());
    ::close(server_fd);
    return;
  }

  // bind attaches socket to address/port; listen switches socket to accept mode.
  if (::bind(server_fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0) {
    RCLCPP_ERROR(this->get_logger(), "Failed to bind HTTP socket: %s", std::strerror(errno));
    ::close(server_fd);
    return;
  }

  if (::listen(server_fd, 16) != 0) {
    RCLCPP_ERROR(this->get_logger(), "Failed to listen HTTP socket: %s", std::strerror(errno));
    ::close(server_fd);
    return;
  }

  sockaddr_in bound_address{};
  socklen_t bound_address_len = sizeof(bound_address);
  // getsockname lets us discover the runtime port (especially when requested port is 0).
  if (::getsockname(server_fd, reinterpret_cast<sockaddr *>(&bound_address), &bound_address_len) == 0) {
    http_bound_port_.store(ntohs(bound_address.sin_port));
  }
  http_server_fd_.store(server_fd);

  // jthread passes stop_token automatically and joins in destructor/assignment.
  http_bridge_thread_ = std::jthread([this, server_fd](std::stop_token stop_token) {
      http_bridge_loop(stop_token, server_fd);
    });

  RCLCPP_INFO(
    this->get_logger(),
    "HTTP bridge enabled at http://%s:%d (snapshot path: %s)",
    http_bind_address_.c_str(), http_bound_port_.load(), snapshot_http_path_.c_str());
}

void MonitorNode::stop_http_bridge()
{
  // Safe no-op when bridge was never started.
  if (!http_bridge_thread_.joinable()) {
    return;
  }

  // Close server fd first so accept/select wakes and the thread can exit quickly.
  const int fd = http_server_fd_.exchange(-1);
  if (fd >= 0) {
    ::shutdown(fd, SHUT_RDWR);
    ::close(fd);
  }

  http_bridge_thread_ = std::jthread();
  http_bound_port_.store(0);
}

void MonitorNode::http_bridge_loop(std::stop_token stop_token, int server_fd)
{
  // Very small HTTP loop: select -> accept -> parse first line -> respond.
  while (!stop_token.stop_requested()) {
    fd_set readfds;
    // FD_ZERO/FD_SET initialize select(2) read-set.
    FD_ZERO(&readfds);
    FD_SET(server_fd, &readfds);

    timeval timeout{};
    timeout.tv_sec = 0;
    timeout.tv_usec = 200000;

    // select blocks until socket readable or timeout expires (polls for stop requests).
    const int ready = ::select(server_fd + 1, &readfds, nullptr, nullptr, &timeout);
    if (ready <= 0) {
      continue;
    }

    sockaddr_in client_addr{};
    socklen_t client_len = sizeof(client_addr);
    const int client_fd = ::accept(server_fd, reinterpret_cast<sockaddr *>(&client_addr), &client_len);
    if (client_fd < 0) {
      continue;
    }

    std::string request;
    char buffer[4096];
    // recv reads raw HTTP request bytes from connected client.
    const auto bytes = ::recv(client_fd, buffer, sizeof(buffer), 0);
    if (bytes > 0) {
      request.assign(buffer, static_cast<size_t>(bytes));
    }

    std::string path = "/";
    if (!request.empty()) {
      const auto line_end = request.find("\r\n");
      const auto line = request.substr(0, line_end);
      const auto method_end = line.find(' ');
      const auto path_end = method_end == std::string::npos ? std::string::npos : line.find(' ', method_end + 1);
      if (method_end != std::string::npos && path_end != std::string::npos) {
        const auto method = line.substr(0, method_end);
        if (method == "GET") {
          path = line.substr(method_end + 1, path_end - method_end - 1);
        } else {
          // Keep parser simple: only GET is needed for snapshot/API polling.
          const auto response = build_http_response(
            "405 Method Not Allowed", "text/plain; charset=utf-8", "Method Not Allowed");
          (void)write_all(client_fd, response);
          ::close(client_fd);
          continue;
        }
      }
    }

    const auto response = handle_http_request(path);
    (void)write_all(client_fd, response);
    // close releases accepted client socket after response write.
    ::close(client_fd);
  }

  // Final server socket cleanup (may be already closed by stop_http_bridge()).
  ::close(server_fd);
  if (http_server_fd_.load() == server_fd) {
    http_server_fd_.store(-1);
  }
}

std::string MonitorNode::build_http_response(
  const std::string & status,
  const std::string & content_type,
  const std::string & body) const
{
  // Minimal HTTP/1.1 response builder with CORS + no-cache headers for live polling.
  std::ostringstream oss;
  oss << "HTTP/1.1 " << status << "\r\n";
  oss << "Content-Type: " << content_type << "\r\n";
  oss << "Cache-Control: no-store\r\n";
  oss << "Access-Control-Allow-Origin: *\r\n";
  oss << "Content-Length: " << body.size() << "\r\n";
  oss << "Connection: close\r\n\r\n";
  oss << body;
  return oss.str();
}

std::string MonitorNode::normalize_path(const std::string & raw_path)
{
  // Ignore query params so routing can compare exact path values.
  auto path = raw_path;
  const auto query_index = path.find('?');
  if (query_index != std::string::npos) {
    path = path.substr(0, query_index);
  }
  if (path.empty()) {
    path = "/";
  }
  return path;
}

std::string MonitorNode::handle_http_request(const std::string & raw_path) const
{
  // Route API first, then static assets, then 404 fallback.
  const auto path = normalize_path(raw_path);
  if (path == snapshot_http_path_) {
    return build_http_response(
      "200 OK", "application/json; charset=utf-8", latest_snapshot_json_locked());
  }

  std::string body;
  std::string content_type;
  if (read_web_asset(path, body, content_type)) {
    return build_http_response("200 OK", content_type, body);
  }

  return build_http_response("404 Not Found", "text/plain; charset=utf-8", "Not Found");
}

bool MonitorNode::read_web_asset(
  const std::string & raw_path,
  std::string & body,
  std::string & content_type) const
{
  // Disabled/empty root means the node only serves JSON endpoint.
  if (web_root_.empty()) {
    return false;
  }

  const auto path = normalize_path(raw_path);
  std::string relative;
  if (path == "/") {
    relative = "index.html";
  } else if (path == "/index.html") {
    relative = "index.html";
  } else if (path == "/app.js") {
    relative = "app.js";
  } else if (path == "/styles.css") {
    relative = "styles.css";
  } else {
    // Intentionally whitelist only known assets to avoid path traversal edge cases.
    return false;
  }

  const auto file_path = std::filesystem::path(web_root_) / relative;
  // ifstream reads static file contents from installed package share directory.
  std::ifstream input(file_path, std::ios::binary);
  if (!input.is_open()) {
    return false;
  }

  std::ostringstream oss;
  oss << input.rdbuf();
  body = oss.str();
  content_type = extension_content_type(relative);
  return true;
}

}  // namespace lan_monitor
