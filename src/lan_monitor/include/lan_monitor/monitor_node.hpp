#ifndef LAN_MONITOR__MONITOR_NODE_HPP_
#define LAN_MONITOR__MONITOR_NODE_HPP_

#include <memory>
#include <string>

#include "lan_monitor/msg/network_snapshot.hpp"
#include "rclcpp/node_interfaces/node_graph_interface.hpp"
#include "rclcpp/rclcpp.hpp"
#include "rmw/qos_profiles.h"
#include "std_msgs/msg/string.hpp"

namespace lan_monitor
{

/// MonitorNode snapshots the ROS graph and publishes structured + JSON summaries.
class MonitorNode : public rclcpp::Node
{
public:
  explicit MonitorNode(
    const rclcpp::NodeOptions & options = rclcpp::NodeOptions(),
    bool start_timer = true);

  /// Immediately scan the ROS graph and return a snapshot (used by the timer and tests).
  lan_monitor::msg::NetworkSnapshot collect_snapshot();

  /// Expose the latest published snapshot for debugging or tests.
  lan_monitor::msg::NetworkSnapshot latest_snapshot() const;

private:
  void publish_snapshot();
  std::string snapshot_to_json(const lan_monitor::msg::NetworkSnapshot & snapshot) const;
  static std::string reliability_to_string(rmw_qos_reliability_policy_t policy);
  static std::string durability_to_string(rmw_qos_durability_policy_t policy);
  static std::string format_endpoint_name(const rclcpp::TopicEndpointInfo & info);
  static std::string json_escape(const std::string & input);

  rclcpp::Publisher<lan_monitor::msg::NetworkSnapshot>::SharedPtr snapshot_pub_;
  rclcpp::Publisher<std_msgs::msg::String>::SharedPtr json_pub_;
  rclcpp::TimerBase::SharedPtr timer_;
  lan_monitor::msg::NetworkSnapshot latest_snapshot_;
  double poll_rate_hz_{1.0};
  std::string snapshot_topic_;
  std::string json_topic_;
  bool emit_json_{false};
};

}  // namespace lan_monitor

#endif  // LAN_MONITOR__MONITOR_NODE_HPP_
