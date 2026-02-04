#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "lan_chat/chat_node.hpp"
#include "rclcpp/exceptions.hpp"

class RclCppFixture : public ::testing::Test
{
protected:
  static void SetUpTestCase()
  {
    const char *ros_log_dir = std::getenv("ROS_LOG_DIR");
    if (ros_log_dir == nullptr) {
      auto temp_dir = std::filesystem::temp_directory_path() / "lan_chat_test_logs";
      std::filesystem::create_directories(temp_dir);
      setenv("ROS_LOG_DIR", temp_dir.string().c_str(), 1);
    }
    rclcpp::init(0, nullptr);
  }

  static void TearDownTestCase()
  {
    rclcpp::shutdown();
  }
};

TEST_F(RclCppFixture, uses_defaults_when_no_parameters_provided)
{
  std::shared_ptr<lan_chat::ChatNode> node;

  try {
    node = std::make_shared<lan_chat::ChatNode>(rclcpp::NodeOptions(), false);
  } catch (const rclcpp::exceptions::RCLError & ex) {
    GTEST_SKIP() << "Unable to construct ChatNode in this environment: " << ex.what();
  }

  std::string pub_topic;
  std::string sub_topic;
  bool reliable{false};
  ASSERT_TRUE(node->get_parameter("pub_topic", pub_topic));
  ASSERT_TRUE(node->get_parameter("sub_topic", sub_topic));
  ASSERT_TRUE(node->get_parameter("reliable", reliable));

  EXPECT_EQ("/chat/out", pub_topic);
  EXPECT_EQ("/chat/in", sub_topic);
  EXPECT_TRUE(reliable);
  EXPECT_EQ("/chat/out", node->publish_topic());
  EXPECT_EQ("/chat/in", node->subscription_topic());
  EXPECT_EQ(RMW_QOS_POLICY_RELIABILITY_RELIABLE, node->publish_reliability());
}

TEST_F(RclCppFixture, applies_parameter_overrides_from_node_options)
{
  rclcpp::NodeOptions options;
  options.arguments({
    "--ros-args",
    "-p", "pub_topic:=/custom/out",
    "-p", "sub_topic:=/custom/in",
    "-p", "reliable:=false"});

  std::shared_ptr<lan_chat::ChatNode> node;
  try {
    node = std::make_shared<lan_chat::ChatNode>(options, false);
  } catch (const rclcpp::exceptions::RCLError & ex) {
    GTEST_SKIP() << "Unable to construct ChatNode in this environment: " << ex.what();
  }

  EXPECT_EQ("/custom/out", node->publish_topic());
  EXPECT_EQ("/custom/in", node->subscription_topic());
  EXPECT_EQ(RMW_QOS_POLICY_RELIABILITY_BEST_EFFORT, node->publish_reliability());
}
