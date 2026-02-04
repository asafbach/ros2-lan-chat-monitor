#include <memory>

#include "lan_monitor/monitor_node.hpp"

int main(int argc, char ** argv)
{
  // Initialize ROS client library before creating any Node instances.
  rclcpp::init(argc, argv);
  // Node behavior is configured via ROS parameters (polling, JSON topic, HTTP bridge, etc.).
  auto node = std::make_shared<lan_monitor::MonitorNode>();
  // Spin enters executor loop and dispatches timers/subscriptions until shutdown.
  rclcpp::spin(node);
  // Shutdown releases ROS resources and terminates middleware participation.
  rclcpp::shutdown();
  return 0;
}
