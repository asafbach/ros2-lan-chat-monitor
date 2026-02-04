#include <memory>

#include "lan_monitor/monitor_node.hpp"

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  auto node = std::make_shared<lan_monitor::MonitorNode>();
  rclcpp::spin(node);
  rclcpp::shutdown();
  return 0;
}
