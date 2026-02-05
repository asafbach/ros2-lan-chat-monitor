#ifndef LAN_MONITOR__SNAPSHOT_HTTPLIB_HTTP_SERVER_HPP_
#define LAN_MONITOR__SNAPSHOT_HTTPLIB_HTTP_SERVER_HPP_

#include <atomic>
#include <memory>
#include <string>

#include "lan_monitor/snapshot_http_server_interface.hpp"
#include "rclcpp/logger.hpp"

namespace lan_monitor
{

/// HTTP backend powered by cpp-httplib when the header is available.
class SnapshotHttplibHttpServer : public ISnapshotHttpServer
{
public:
  SnapshotHttplibHttpServer(
    rclcpp::Logger logger,
    SnapshotHttpServerOptions options,
    SnapshotJsonProvider snapshot_json_provider);
  ~SnapshotHttplibHttpServer() override;

  bool start() override;
  void stop() override;
  int bound_port() const override;

private:
  // Hide cpp-httplib concrete types from the public header.
  class Impl;

  rclcpp::Logger logger_;
  SnapshotHttpServerOptions options_;
  SnapshotJsonProvider snapshot_json_provider_;
  std::unique_ptr<Impl> impl_;
  std::atomic<int> bound_port_{0};
};

}  // namespace lan_monitor

#endif  // LAN_MONITOR__SNAPSHOT_HTTPLIB_HTTP_SERVER_HPP_
