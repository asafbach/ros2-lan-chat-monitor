#include <memory>

#include "lan_chat/chat_node.hpp"

int main(int argc, char **argv)
{
  // Standard ROS 2 C++ entry point: init, spin the node, then shutdown.
  rclcpp::init(argc, argv);
  auto node = std::make_shared<lan_chat::ChatNode>();
  rclcpp::spin(node);
  rclcpp::shutdown();
  return 0;
}
