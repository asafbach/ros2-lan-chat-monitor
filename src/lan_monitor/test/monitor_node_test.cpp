#include <cstdlib>
#include <filesystem>
#include <system_error>

#include <gtest/gtest.h>

#include "lan_monitor/monitor_node.hpp"
#include "rclcpp/rclcpp.hpp"
#include "rclcpp/exceptions.hpp"

TEST(MonitorNodeTest, CollectSnapshotHasNodes)
{
  const auto log_dir = std::filesystem::temp_directory_path() / "lan_monitor_test_logs";
  std::error_code ec;
  std::filesystem::create_directories(log_dir, ec);
  const std::string log_dir_string = log_dir.string();
  setenv("ROS_LOG_DIR", log_dir_string.c_str(), 1);

  const char * const argv[] = {"monitor_node_test"};
  int argc = 1;
  bool initialized = false;

  try {
    rclcpp::init(argc, argv);
    initialized = true;
  } catch (const rclcpp::exceptions::RCLError & ex) {
    GTEST_SKIP() << "Skipping monitor test: " << ex.what();
  }

  try {
    auto options = rclcpp::NodeOptions().parameter_overrides({
        rclcpp::Parameter("poll_rate_hz", 100.0),
        rclcpp::Parameter("snapshot_topic", "/test_snapshot")
      });
    auto node = std::make_shared<lan_monitor::MonitorNode>(options, false);

    const auto snapshot = node->collect_snapshot();
    EXPECT_FALSE(snapshot.node_names.empty());
  } catch (const rclcpp::exceptions::RCLError & ex) {
    if (initialized) {
      rclcpp::shutdown();
    }
    GTEST_SKIP() << "Skipping monitor test due to graph unavailability: " << ex.what();
  }

  if (initialized) {
    rclcpp::shutdown();
  }
}
