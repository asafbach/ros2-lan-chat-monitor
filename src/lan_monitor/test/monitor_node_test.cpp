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

// Sends a tiny HTTP GET request and returns only the response body.
std::string http_get_response_body(const std::string & host, int port, const std::string & path)
{
  // socket(2) allocates a TCP socket file descriptor.
  const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    return "";
  }

  sockaddr_in address{};
  address.sin_family = AF_INET;
  // htons converts host-endian integer to network byte order.
  address.sin_port = htons(static_cast<uint16_t>(port));
  // inet_pton parses "127.0.0.1" style strings into binary address bytes.
  if (::inet_pton(AF_INET, host.c_str(), &address.sin_addr) != 1) {
    ::close(fd);
    return "";
  }

  // connect opens TCP session to the monitor's embedded HTTP server.
  if (::connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0) {
    ::close(fd);
    return "";
  }

  const std::string request =
    "GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n";
  // send transmits the request bytes on the connected socket.
  if (::send(fd, request.data(), request.size(), 0) < 0) {
    ::close(fd);
    return "";
  }

  std::string response;
  char buffer[2048];
  while (true) {
    // recv reads available bytes until peer closes or an error occurs.
    const auto n = ::recv(fd, buffer, sizeof(buffer), 0);
    if (n <= 0) {
      break;
    }
    response.append(buffer, static_cast<size_t>(n));
  }
  // close returns file descriptor resources to the OS.
  ::close(fd);

  // Split HTTP headers from body at CRLF CRLF boundary.
  const auto body_start = response.find("\r\n\r\n");
  if (body_start == std::string::npos) {
    return "";
  }
  return response.substr(body_start + 4);
}

}  // namespace

TEST(MonitorNodeTest, CollectSnapshotHasNodes)
{
  // Use temp log directory so tests don't rely on machine-global ROS log paths.
  const auto log_dir = std::filesystem::temp_directory_path() / "lan_monitor_test_logs";
  std::error_code ec;
  // create_directories is idempotent and avoids failure if dir already exists.
  std::filesystem::create_directories(log_dir, ec);
  const std::string log_dir_string = log_dir.string();
  // setenv tells rclcpp where to write logs during this test run.
  setenv("ROS_LOG_DIR", log_dir_string.c_str(), 1);

  const char * const argv[] = {"monitor_node_test"};
  int argc = 1;
  bool initialized = false;

  try {
    // rclcpp::init must be called once per process before using ROS APIs.
    rclcpp::init(argc, argv);
    initialized = true;
  } catch (const rclcpp::exceptions::RCLError & ex) {
    GTEST_SKIP() << "Skipping monitor test: " << ex.what();
  }

  try {
    // parameter_overrides lets tests configure node behavior without YAML files.
    auto options = rclcpp::NodeOptions().parameter_overrides({
        rclcpp::Parameter("poll_rate_hz", 100.0),
        rclcpp::Parameter("snapshot_topic", "/test_snapshot")
      });
    // start_timer=false keeps test deterministic and avoids background periodic work.
    auto node = std::make_shared<lan_monitor::MonitorNode>(options, false);

    // Directly call snapshot collection to validate graph discovery path.
    const auto snapshot = node->collect_snapshot();
    EXPECT_FALSE(snapshot.node_names.empty());
  } catch (const rclcpp::exceptions::RCLError & ex) {
    if (initialized) {
      rclcpp::shutdown();
    }
    GTEST_SKIP() << "Skipping monitor test due to graph unavailability: " << ex.what();
  }

  if (initialized) {
    // Always pair init with shutdown in same test process.
    rclcpp::shutdown();
  }
}

TEST(MonitorNodeTest, HttpBridgeReturnsSnapshotJson)
{
  const char * const argv[] = {"monitor_node_http_test"};
  int argc = 1;
  bool initialized = false;

  try {
    // Start ROS once so node constructor can create publishers/timers safely.
    rclcpp::init(argc, argv);
    initialized = true;
  } catch (const rclcpp::exceptions::RCLError & ex) {
    GTEST_SKIP() << "Skipping HTTP bridge test: " << ex.what();
  }

  try {
    // Use ephemeral port (0) so tests don't collide on fixed HTTP ports.
    auto options = rclcpp::NodeOptions().parameter_overrides({
        rclcpp::Parameter("enable_http_bridge", true),
        rclcpp::Parameter("http_bind_address", "127.0.0.1"),
        rclcpp::Parameter("http_port", 0),
        rclcpp::Parameter("http_snapshot_path", "/api/snapshot")
      });

    // start_timer=false avoids timing races unrelated to HTTP behavior.
    auto node = std::make_shared<lan_monitor::MonitorNode>(options, false);

    // Build deterministic mock payload so we can assert exact JSON fragments.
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

    // Inject snapshot directly, bypassing DDS discovery dependencies in CI.
    node->set_latest_snapshot_for_test(snapshot);

    int port = 0;
    for (int i = 0; i < 50; ++i) {
      // http_port() returns non-zero once bind/listen setup completed.
      port = node->http_port();
      if (port > 0) {
        break;
      }
      // Short sleep prevents busy-spin while waiting for startup.
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }

    ASSERT_GT(port, 0) << "HTTP bridge did not bind to a port";

    // Query endpoint over real TCP to validate full request -> response path.
    const auto body = http_get_response_body("127.0.0.1", port, "/api/snapshot");
    ASSERT_FALSE(body.empty());
    // Validate key contract fields used by the frontend parser.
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
    // Ensures clean middleware teardown even on partial test execution.
    rclcpp::shutdown();
  }
}
