#include "lan_monitor/snapshot_httplib_http_server.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>
#include <utility>

#include "rclcpp/logging.hpp"

#if __has_include(<httplib.h>)
#include <httplib.h>
#define LAN_MONITOR_HAS_HTTPLIB 1
#else
// Build keeps compiling even when cpp-httplib is not installed.
#define LAN_MONITOR_HAS_HTTPLIB 0
#endif

namespace lan_monitor
{

namespace
{

#if LAN_MONITOR_HAS_HTTPLIB
std::string extension_content_type(const std::string & path)
{
  if (path.ends_with(".html")) {
    return "text/html; charset=utf-8";
  }
  if (path.ends_with(".css")) {
    return "text/css; charset=utf-8";
  }
  if (path.ends_with(".js")) {
    return "application/javascript; charset=utf-8";
  }
  if (path.ends_with(".json")) {
    return "application/json; charset=utf-8";
  }
  return "text/plain; charset=utf-8";
}
#endif

}  // namespace

#if LAN_MONITOR_HAS_HTTPLIB
class SnapshotHttplibHttpServer::Impl
{
public:
  // Server owns routes; thread runs blocking listen loop.
  httplib::Server server;
  std::thread thread;
};
#else
class SnapshotHttplibHttpServer::Impl
{
};
#endif

SnapshotHttplibHttpServer::SnapshotHttplibHttpServer(
  rclcpp::Logger logger,
  SnapshotHttpServerOptions options,
  SnapshotJsonProvider snapshot_json_provider)
: logger_(std::move(logger)),
  options_(std::move(options)),
  snapshot_json_provider_(std::move(snapshot_json_provider)),
  impl_(std::make_unique<Impl>())
{
}

SnapshotHttplibHttpServer::~SnapshotHttplibHttpServer()
{
  stop();
}

bool SnapshotHttplibHttpServer::start()
{
#if !LAN_MONITOR_HAS_HTTPLIB
  RCLCPP_ERROR(
    logger_,
    "httplib backend requested but <httplib.h> is not available in this build environment");
  return false;
#else
  // Idempotent startup if already running.
  if (bound_port_.load() > 0) {
    return true;
  }

  // Snapshot API endpoint used by UI polling.
  impl_->server.Get(options_.snapshot_path, [this](const httplib::Request &, httplib::Response & res) {
    res.set_header("Cache-Control", "no-store");
    res.set_header("Access-Control-Allow-Origin", "*");
    res.set_content(snapshot_json_provider_(), "application/json; charset=utf-8");
  });

  const auto serve_file = [this](const std::string & relative) {
      return [this, relative](const httplib::Request &, httplib::Response & res) {
          // Allow running as API-only server when no web root is configured.
          if (options_.web_root.empty()) {
            res.status = 404;
            res.set_content("Not Found", "text/plain; charset=utf-8");
            return;
          }

          const auto file_path = std::filesystem::path(options_.web_root) / relative;
          std::ifstream input(file_path, std::ios::binary);
          if (!input.is_open()) {
            res.status = 404;
            res.set_content("Not Found", "text/plain; charset=utf-8");
            return;
          }

          std::ostringstream oss;
          oss << input.rdbuf();
          res.set_header("Cache-Control", "no-store");
          res.set_header("Access-Control-Allow-Origin", "*");
          res.set_content(oss.str(), extension_content_type(relative));
        };
    };

  impl_->server.Get("/", serve_file("index.html"));
  impl_->server.Get("/index.html", serve_file("index.html"));
  impl_->server.Get("/app.js", serve_file("app.js"));
  impl_->server.Get("/styles.css", serve_file("styles.css"));

  if (options_.port < 0 || options_.port > 65535) {
    RCLCPP_ERROR(logger_, "Invalid http_port=%ld", options_.port);
    return false;
  }

  const auto port = impl_->server.bind_to_port(options_.bind_address, static_cast<int>(options_.port));
  if (port <= 0) {
    RCLCPP_ERROR(logger_, "Failed to bind httplib server on %s:%ld", options_.bind_address.c_str(), options_.port);
    return false;
  }

  bound_port_.store(port);
  // cpp-httplib listen loop is blocking, so run on dedicated thread.
  impl_->thread = std::thread([this]() {
      impl_->server.listen_after_bind();
    });

  RCLCPP_INFO(
    logger_,
    "HTTP bridge (httplib) enabled at http://%s:%d (snapshot path: %s)",
    options_.bind_address.c_str(), bound_port_.load(), options_.snapshot_path.c_str());
  return true;
#endif
}

void SnapshotHttplibHttpServer::stop()
{
#if LAN_MONITOR_HAS_HTTPLIB
  // stop() unblocks listen_after_bind; then join worker thread.
  impl_->server.stop();
  if (impl_->thread.joinable()) {
    impl_->thread.join();
  }
#endif
  bound_port_.store(0);
}

int SnapshotHttplibHttpServer::bound_port() const
{
  return bound_port_.load();
}

}  // namespace lan_monitor
