#ifndef LAN_CHAT__CHAT_NODE_HPP_
#define LAN_CHAT__CHAT_NODE_HPP_

#include <memory>
#include <string>
#include <thread>

#include "rclcpp/rclcpp.hpp"
#include "rmw/types.h"
#include "std_msgs/msg/string.hpp"

namespace lan_chat
{

/// Simple CLI chat node that relays stdin to a configurable publisher while logging received frames.
class ChatNode : public rclcpp::Node
{
public:
  explicit ChatNode(
    const rclcpp::NodeOptions & options = rclcpp::NodeOptions(),
    bool enable_input_thread = true);

  ~ChatNode() override;

  /// Return the topic currently used for publishing outgoing chat messages.
  std::string publish_topic() const;

  /// Return the topic currently used for subscriptions.
  std::string subscription_topic() const;

  /// Convenience helper for tests to inspect the reliability setting in use.
  rmw_qos_reliability_policy_t publish_reliability() const;

private:
  rclcpp::Publisher<std_msgs::msg::String>::SharedPtr pub_;
  rclcpp::Subscription<std_msgs::msg::String>::SharedPtr sub_;
  std::jthread input_thread_;
  std::string pub_topic_;
  std::string sub_topic_;
  bool reliable_{true};
  bool enable_input_thread_{true};
};

}  // namespace lan_chat

#endif  // LAN_CHAT__CHAT_NODE_HPP_
