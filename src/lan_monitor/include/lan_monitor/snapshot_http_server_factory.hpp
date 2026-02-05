#ifndef LAN_MONITOR__SNAPSHOT_HTTP_SERVER_FACTORY_HPP_
#define LAN_MONITOR__SNAPSHOT_HTTP_SERVER_FACTORY_HPP_

#include <memory>
#include <string>

#include "lan_monitor/snapshot_http_server_interface.hpp"
#include "rclcpp/logger.hpp"

namespace lan_monitor
{

/// Create requested HTTP backend instance (falls back to socket when unknown).
std::unique_ptr<ISnapshotHttpServer> make_snapshot_http_server(
  const std::string & backend,
  rclcpp::Logger logger,
  SnapshotHttpServerOptions options,
  SnapshotJsonProvider snapshot_json_provider);

}  // namespace lan_monitor

#endif  // LAN_MONITOR__SNAPSHOT_HTTP_SERVER_FACTORY_HPP_
