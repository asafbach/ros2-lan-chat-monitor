#include "lan_monitor/snapshot_http_server_factory.hpp"

#include <memory>
#include <utility>

#include "lan_monitor/snapshot_http_server.hpp"
#include "lan_monitor/snapshot_httplib_http_server.hpp"
#include "rclcpp/logging.hpp"

namespace lan_monitor
{

std::unique_ptr<ISnapshotHttpServer> make_snapshot_http_server(
  const std::string & backend,
  rclcpp::Logger logger,
  SnapshotHttpServerOptions options,
  SnapshotJsonProvider snapshot_json_provider)
{
  // Prefer explicit backend selection so behavior is predictable from parameters.
  if (backend == "httplib") {
    return std::make_unique<SnapshotHttplibHttpServer>(
      logger,
      std::move(options),
      std::move(snapshot_json_provider));
  }

  if (backend != "socket") {
    // Unknown values degrade gracefully to the existing socket implementation.
    RCLCPP_WARN(
      logger,
      "Unknown http_server_backend '%s'; using socket backend",
      backend.c_str());
  }

  return std::make_unique<SnapshotHttpSocketServer>(
    logger,
    std::move(options),
    std::move(snapshot_json_provider));
}

}  // namespace lan_monitor
