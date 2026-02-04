#include <iostream>
#include <stop_token>

#include "lan_chat/chat_node.hpp"

namespace lan_chat
{

ChatNode::ChatNode( const rclcpp::NodeOptions & options, bool enable_input_thread)
: rclcpp::Node("lan_chat", options), enable_input_thread_(enable_input_thread)
{
  // enable_input_thread lets integration tests or launch files suppress the stdin reader when
  // interactive publishing would hang automation; it defaults to true for regular CLI usage.
  // Parameters
  this->declare_parameter<std::string>("pub_topic", "/chat/out");
  this->declare_parameter<std::string>("sub_topic", "/chat/in");
  this->declare_parameter<bool>("reliable", true);

  pub_topic_ = this->get_parameter("pub_topic").as_string();
  sub_topic_ = this->get_parameter("sub_topic").as_string();
  reliable_ = this->get_parameter("reliable").as_bool();

  rclcpp::QoS qos(10);
  qos = reliable_ ? qos.reliable() : qos.best_effort();

  pub_ = this->create_publisher<std_msgs::msg::String>(pub_topic_, qos);
  sub_ = this->create_subscription<std_msgs::msg::String>(
    sub_topic_, qos,
    [this](std_msgs::msg::String::SharedPtr msg) {
      RCLCPP_INFO(this->get_logger(), "RX: '%s'", msg->data.c_str());
    });

  RCLCPP_INFO(this->get_logger(),
    "Publishing to %s | Subscribing to %s | QoS: %s",
    pub_topic_.c_str(), sub_topic_.c_str(), reliable_ ? "RELIABLE" : "BEST_EFFORT");

  if (enable_input_thread_) {
    // Thread to read stdin and publish, RAII-managed via std::jthread.
    input_thread_ = std::jthread([this](std::stop_token stop_token) {
        std::string line;
        while (rclcpp::ok() && !stop_token.stop_requested()) {
          if (!std::getline(std::cin, line)) {
            break;
          }
          auto msg = std_msgs::msg::String();
          msg.data = line;
          pub_->publish(msg);
        }
      });
  }
}

ChatNode::~ChatNode()
{
  if (input_thread_.joinable()) {
    input_thread_.request_stop();
    input_thread_.join();
  }
}

std::string ChatNode::publish_topic() const
{
  return pub_topic_;
}

std::string ChatNode::subscription_topic() const
{
  return sub_topic_;
}

rmw_qos_reliability_policy_t ChatNode::publish_reliability() const
{
  if (pub_) {
    return pub_->get_actual_qos().get_rmw_qos_profile().reliability;
  }
  return reliable_ ? RMW_QOS_POLICY_RELIABILITY_RELIABLE :
         RMW_QOS_POLICY_RELIABILITY_BEST_EFFORT;
}

}  // namespace lan_chat
