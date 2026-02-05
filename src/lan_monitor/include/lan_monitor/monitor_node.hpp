#ifndef LAN_MONITOR__MONITOR_NODE_HPP_
#define LAN_MONITOR__MONITOR_NODE_HPP_

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

#include "lan_monitor/msg/network_snapshot.hpp"
#include "rclcpp/node_interfaces/node_graph_interface.hpp"
#include "rclcpp/rclcpp.hpp"
#include "rmw/qos_profiles.h"
#include "std_msgs/msg/string.hpp"

namespace lan_monitor
{

class ISnapshotHttpServer;

/// MonitorNode snapshots the ROS graph and publishes structured + JSON summaries.
///
/// Optional HTTP bridge serves:
/// - GET /api/snapshot : latest snapshot JSON
/// - GET /             : web UI assets (if installed)
class MonitorNode : public rclcpp::Node
{
public:
  explicit MonitorNode(
    const rclcpp::NodeOptions & options = rclcpp::NodeOptions(),
    bool start_timer = true);

  ~MonitorNode() override;

  /// Immediately scan the ROS graph and return a snapshot (used by the timer and tests).
  lan_monitor::msg::NetworkSnapshot collect_snapshot();

  /// Expose the latest published snapshot for debugging or tests.
  lan_monitor::msg::NetworkSnapshot latest_snapshot() const;

  /// Test hook for deterministic HTTP bridge integration tests.
  void set_latest_snapshot_for_test(const lan_monitor::msg::NetworkSnapshot & snapshot);

  /// Returns the active HTTP port. 0 means bridge disabled or not bound yet.
  int http_port() const;

private:
  /// Collect + publish one snapshot tick to ROS topics.
  void publish_snapshot();
  /// Replace cached snapshot state (typed + JSON) atomically.
  void update_latest_snapshot(const lan_monitor::msg::NetworkSnapshot & snapshot);
  /// Return cached JSON under lock for HTTP responses.
  std::string latest_snapshot_json_locked() const;

  /// Convert rmw reliability enum to UI-friendly string.
  static std::string reliability_to_string(rmw_qos_reliability_policy_t policy);
  /// Convert rmw durability enum to UI-friendly string.
  static std::string durability_to_string(rmw_qos_durability_policy_t policy);
  /// Join namespace + node name into a canonical endpoint string.
  static std::string format_endpoint_name(const rclcpp::TopicEndpointInfo & info);
  rclcpp::Publisher<lan_monitor::msg::NetworkSnapshot>::SharedPtr snapshot_pub_;
  rclcpp::Publisher<std_msgs::msg::String>::SharedPtr json_pub_;
  rclcpp::TimerBase::SharedPtr timer_;

  // Guard latest snapshot state shared by ROS timer thread and HTTP bridge thread.
  mutable std::mutex snapshot_mutex_;
  lan_monitor::msg::NetworkSnapshot latest_snapshot_;
  std::string latest_snapshot_json_;

  double poll_rate_hz_{1.0};
  std::string snapshot_topic_;
  std::string json_topic_;
  bool emit_json_{false};

  bool enable_http_bridge_{false};
  std::string http_bind_address_;
  int64_t http_port_parameter_{8080};
  std::string http_server_backend_;
  std::string snapshot_http_path_;
  std::string web_root_;
  std::unique_ptr<ISnapshotHttpServer> http_server_;
};

}  // namespace lan_monitor

#endif  // LAN_MONITOR__MONITOR_NODE_HPP_
