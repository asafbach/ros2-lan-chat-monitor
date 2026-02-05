#ifndef LAN_MONITOR__SNAPSHOT_HTTP_SERVER_INTERFACE_HPP_
#define LAN_MONITOR__SNAPSHOT_HTTP_SERVER_INTERFACE_HPP_

#include <cstdint>
#include <functional>
#include <string>

namespace lan_monitor
{

/// Common configuration consumed by all HTTP backend implementations.
struct SnapshotHttpServerOptions
{
  /// IPv4 address to bind (kept explicit to avoid accidental external exposure).
  std::string bind_address{"127.0.0.1"};
  /// Listening port; 0 asks the OS to allocate an ephemeral port.
  int64_t port{8080};
  /// Path that serves the latest snapshot JSON payload.
  std::string snapshot_path{"/api/snapshot"};
  /// Optional static asset root for index.html/app.js/styles.css.
  std::string web_root;
};

/// Callback returning latest snapshot JSON on each HTTP request.
using SnapshotJsonProvider = std::function<std::string()>;

/// Runtime contract for pluggable HTTP server backends.
class ISnapshotHttpServer
{
public:
  virtual ~ISnapshotHttpServer() = default;

  /// Start serving HTTP traffic; returns false when startup fails.
  virtual bool start() = 0;
  /// Stop serving and release network/thread resources.
  virtual void stop() = 0;
  /// Returns active bound port. 0 means not running or bind failed.
  virtual int bound_port() const = 0;
};

}  // namespace lan_monitor

#endif  // LAN_MONITOR__SNAPSHOT_HTTP_SERVER_INTERFACE_HPP_
