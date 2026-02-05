#ifndef LAN_MONITOR__SNAPSHOT_HTTP_SERVER_HPP_
#define LAN_MONITOR__SNAPSHOT_HTTP_SERVER_HPP_

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>

#include "lan_monitor/snapshot_http_server_interface.hpp"
#include "rclcpp/logger.hpp"

namespace lan_monitor
{

/// Minimal HTTP backend implemented directly on POSIX sockets.
class SnapshotHttpSocketServer : public ISnapshotHttpServer
{
public:
  SnapshotHttpSocketServer(
    rclcpp::Logger logger,
    SnapshotHttpServerOptions options,
    SnapshotJsonProvider snapshot_json_provider);
  ~SnapshotHttpSocketServer() override;

  bool start() override;
  void stop() override;
  int bound_port() const override;

private:
  // Blocking accept/read/write loop on a dedicated thread.
  void server_loop(std::stop_token stop_token, int server_fd);
  // Build raw HTTP/1.1 response text (status + headers + body).
  std::string build_http_response(
    const std::string & status,
    const std::string & content_type,
    const std::string & body) const;
  // Route snapshot API requests and whitelisted static assets.
  std::string handle_http_request(const std::string & raw_path) const;
  // Read known static files from options_.web_root.
  bool read_web_asset(
    const std::string & raw_path,
    std::string & body,
    std::string & content_type) const;
  // Drop query string and normalize empty paths.
  static std::string normalize_path(const std::string & raw_path);

  rclcpp::Logger logger_;
  SnapshotHttpServerOptions options_;
  SnapshotJsonProvider snapshot_json_provider_;
  // jthread provides stop token + join during teardown.
  std::jthread server_thread_;
  std::atomic<int> bound_port_{0};
  std::atomic<int> server_fd_{-1};
};

}  // namespace lan_monitor

#endif  // LAN_MONITOR__SNAPSHOT_HTTP_SERVER_HPP_
