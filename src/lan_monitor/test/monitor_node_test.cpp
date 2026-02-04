#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <thread>

#include <gtest/gtest.h>

#include "lan_monitor/monitor_node.hpp"
#include "lan_monitor/msg/topic_summary.hpp"
#include "rclcpp/exceptions.hpp"
#include "rclcpp/rclcpp.hpp"

namespace
{

std::string http_get_response_body(const std::string & host, int port, const std::string & path)
{
  const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    return "";
  }

  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(static_cast<uint16_t>(port));
  if (::inet_pton(AF_INET, host.c_str(), &address.sin_addr) != 1) {
    ::close(fd);
    return "";
  }

  if (::connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0) {
    ::close(fd);
    return "";
  }

  const std::string request =
    "GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n";
  if (::send(fd, request.data(), request.size(), 0) < 0) {
    ::close(fd);
    return "";
  }

  std::string response;
  char buffer[2048];
  while (true) {
    const auto n = ::recv(fd, buffer, sizeof(buffer), 0);
    if (n <= 0) {
      break;
    }
    response.append(buffer, static_cast<size_t>(n));
  }
  ::close(fd);

  const auto body_start = response.find("\r\n\r\n");
  if (body_start == std::string::npos) {
    return "";
  }
  return response.substr(body_start + 4);
}

}  // namespace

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

TEST(MonitorNodeTest, HttpBridgeReturnsSnapshotJson)
{
  const char * const argv[] = {"monitor_node_http_test"};
  int argc = 1;
  bool initialized = false;

  try {
    rclcpp::init(argc, argv);
    initialized = true;
  } catch (const rclcpp::exceptions::RCLError & ex) {
    GTEST_SKIP() << "Skipping HTTP bridge test: " << ex.what();
  }

  try {
    auto options = rclcpp::NodeOptions().parameter_overrides({
        rclcpp::Parameter("enable_http_bridge", true),
        rclcpp::Parameter("http_bind_address", "127.0.0.1"),
        rclcpp::Parameter("http_port", 0),
        rclcpp::Parameter("http_snapshot_path", "/api/snapshot")
      });

    auto node = std::make_shared<lan_monitor::MonitorNode>(options, false);

    lan_monitor::msg::NetworkSnapshot snapshot;
    snapshot.stamp.sec = 42;
    snapshot.stamp.nanosec = 123456789;
    snapshot.node_names.push_back("/mock_node");

    lan_monitor::msg::TopicSummary topic;
    topic.name = "/lan_chat/messages";
    topic.type = "std_msgs/msg/String";
    topic.reliability = "reliable";
    topic.durability = "volatile";
    topic.publishers.push_back("/chat_publisher");
    topic.subscribers.push_back("/chat_subscriber");
    snapshot.topics.push_back(topic);

    node->set_latest_snapshot_for_test(snapshot);

    int port = 0;
    for (int i = 0; i < 50; ++i) {
      port = node->http_port();
      if (port > 0) {
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }

    ASSERT_GT(port, 0) << "HTTP bridge did not bind to a port";

    const auto body = http_get_response_body("127.0.0.1", port, "/api/snapshot");
    ASSERT_FALSE(body.empty());
    EXPECT_EQ(body.front(), '{');
    EXPECT_NE(body.find("\"stamp\":"), std::string::npos);
    EXPECT_NE(body.find("\"nodes\":[\"/mock_node\"]"), std::string::npos);
    EXPECT_NE(body.find("\"name\":\"/lan_chat/messages\""), std::string::npos);
    EXPECT_NE(body.find("\"publishers\":[\"/chat_publisher\"]"), std::string::npos);
  } catch (const rclcpp::exceptions::RCLError & ex) {
    if (initialized) {
      rclcpp::shutdown();
    }
    GTEST_SKIP() << "Skipping HTTP bridge test due to RCL error: " << ex.what();
  }

  if (initialized) {
    rclcpp::shutdown();
  }
}
