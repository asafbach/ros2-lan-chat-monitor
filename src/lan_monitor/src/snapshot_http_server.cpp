#include "lan_monitor/snapshot_http_server.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

#include "rclcpp/logging.hpp"

namespace lan_monitor
{

namespace
{

bool write_all(int fd, const std::string & data)
{
  // send(2) may perform partial writes, so flush in a loop.
  size_t offset = 0;
  while (offset < data.size()) {
    const auto sent = ::send(fd, data.data() + offset, data.size() - offset, 0);
    if (sent <= 0) {
      return false;
    }
    offset += static_cast<size_t>(sent);
  }
  return true;
}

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

}  // namespace

SnapshotHttpSocketServer::SnapshotHttpSocketServer(
  rclcpp::Logger logger,
  SnapshotHttpServerOptions options,
  SnapshotJsonProvider snapshot_json_provider)
: logger_(std::move(logger)),
  options_(std::move(options)),
  snapshot_json_provider_(std::move(snapshot_json_provider))
{
}

SnapshotHttpSocketServer::~SnapshotHttpSocketServer()
{
  stop();
}

bool SnapshotHttpSocketServer::start()
{
  // Idempotent startup keeps constructor/restart paths simple.
  if (server_thread_.joinable()) {
    return true;
  }

  if (options_.port < 0 || options_.port > 65535) {
    RCLCPP_ERROR(logger_, "Invalid http_port=%ld", options_.port);
    return false;
  }

  const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    RCLCPP_ERROR(logger_, "Failed to create HTTP socket: %s", std::strerror(errno));
    return false;
  }

  int enable = 1;
  // Allow quick relaunch without waiting for TIME_WAIT sockets.
  if (::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable)) != 0) {
    RCLCPP_WARN(logger_, "SO_REUSEADDR failed: %s", std::strerror(errno));
  }

  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(static_cast<uint16_t>(options_.port));
  if (::inet_pton(AF_INET, options_.bind_address.c_str(), &address.sin_addr) != 1) {
    RCLCPP_ERROR(logger_, "Invalid http_bind_address: %s", options_.bind_address.c_str());
    ::close(fd);
    return false;
  }

  if (::bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0) {
    RCLCPP_ERROR(logger_, "Failed to bind HTTP socket: %s", std::strerror(errno));
    ::close(fd);
    return false;
  }

  if (::listen(fd, 16) != 0) {
    RCLCPP_ERROR(logger_, "Failed to listen HTTP socket: %s", std::strerror(errno));
    ::close(fd);
    return false;
  }

  sockaddr_in bound_address{};
  socklen_t bound_address_len = sizeof(bound_address);
  if (::getsockname(fd, reinterpret_cast<sockaddr *>(&bound_address), &bound_address_len) == 0) {
    bound_port_.store(ntohs(bound_address.sin_port));
  }
  server_fd_.store(fd);

  server_thread_ = std::jthread([this, fd](std::stop_token stop_token) {
      server_loop(stop_token, fd);
    });

  RCLCPP_INFO(
    logger_,
    "HTTP bridge enabled at http://%s:%d (snapshot path: %s)",
    options_.bind_address.c_str(), bound_port_.load(), options_.snapshot_path.c_str());

  return true;
}

void SnapshotHttpSocketServer::stop()
{
  // Safe no-op when server was never started.
  if (!server_thread_.joinable()) {
    return;
  }

  const int fd = server_fd_.exchange(-1);
  if (fd >= 0) {
    // Shutdown wakes select/accept quickly so thread can exit.
    ::shutdown(fd, SHUT_RDWR);
    ::close(fd);
  }

  server_thread_ = std::jthread();
  bound_port_.store(0);
}

int SnapshotHttpSocketServer::bound_port() const
{
  return bound_port_.load();
}

void SnapshotHttpSocketServer::server_loop(std::stop_token stop_token, int fd)
{
  // Tiny loop: wait socket readability -> parse request line -> respond.
  while (!stop_token.stop_requested()) {
    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(fd, &readfds);

    timeval timeout{};
    timeout.tv_sec = 0;
    timeout.tv_usec = 200000;

    const int ready = ::select(fd + 1, &readfds, nullptr, nullptr, &timeout);
    if (ready <= 0) {
      continue;
    }

    sockaddr_in client_addr{};
    socklen_t client_len = sizeof(client_addr);
    const int client_fd = ::accept(fd, reinterpret_cast<sockaddr *>(&client_addr), &client_len);
    if (client_fd < 0) {
      continue;
    }

    std::string request;
    char buffer[4096];
    const auto bytes = ::recv(client_fd, buffer, sizeof(buffer), 0);
    if (bytes > 0) {
      request.assign(buffer, static_cast<size_t>(bytes));
    }

    std::string path = "/";
    if (!request.empty()) {
      const auto line_end = request.find("\r\n");
      const auto line = request.substr(0, line_end);
      const auto method_end = line.find(' ');
      const auto path_end = method_end == std::string::npos ? std::string::npos : line.find(' ', method_end + 1);
      if (method_end != std::string::npos && path_end != std::string::npos) {
        const auto method = line.substr(0, method_end);
        if (method == "GET") {
          path = line.substr(method_end + 1, path_end - method_end - 1);
        } else {
          // Keep protocol surface minimal for the UI polling use-case.
          const auto response = build_http_response(
            "405 Method Not Allowed", "text/plain; charset=utf-8", "Method Not Allowed");
          (void)write_all(client_fd, response);
          ::close(client_fd);
          continue;
        }
      }
    }

    const auto response = handle_http_request(path);
    (void)write_all(client_fd, response);
    ::close(client_fd);
  }

  ::close(fd);
  if (server_fd_.load() == fd) {
    server_fd_.store(-1);
  }
}

std::string SnapshotHttpSocketServer::build_http_response(
  const std::string & status,
  const std::string & content_type,
  const std::string & body) const
{
  // Add CORS + no-cache headers for browser-based polling.
  std::ostringstream oss;
  oss << "HTTP/1.1 " << status << "\r\n";
  oss << "Content-Type: " << content_type << "\r\n";
  oss << "Cache-Control: no-store\r\n";
  oss << "Access-Control-Allow-Origin: *\r\n";
  oss << "Content-Length: " << body.size() << "\r\n";
  oss << "Connection: close\r\n\r\n";
  oss << body;
  return oss.str();
}

std::string SnapshotHttpSocketServer::normalize_path(const std::string & raw_path)
{
  auto path = raw_path;
  const auto query_index = path.find('?');
  if (query_index != std::string::npos) {
    path = path.substr(0, query_index);
  }
  if (path.empty()) {
    path = "/";
  }
  return path;
}

std::string SnapshotHttpSocketServer::handle_http_request(const std::string & raw_path) const
{
  const auto path = normalize_path(raw_path);
  if (path == options_.snapshot_path) {
    return build_http_response(
      "200 OK", "application/json; charset=utf-8", snapshot_json_provider_());
  }

  std::string body;
  std::string content_type;
  if (read_web_asset(path, body, content_type)) {
    return build_http_response("200 OK", content_type, body);
  }

  return build_http_response("404 Not Found", "text/plain; charset=utf-8", "Not Found");
}

bool SnapshotHttpSocketServer::read_web_asset(
  const std::string & raw_path,
  std::string & body,
  std::string & content_type) const
{
  // Empty root means API-only mode.
  if (options_.web_root.empty()) {
    return false;
  }

  const auto path = normalize_path(raw_path);
  std::string relative;
  if (path == "/" || path == "/index.html") {
    relative = "index.html";
  } else if (path == "/app.js") {
    relative = "app.js";
  } else if (path == "/styles.css") {
    relative = "styles.css";
  } else {
    // Whitelist known files to avoid path traversal edge cases.
    return false;
  }

  const auto file_path = std::filesystem::path(options_.web_root) / relative;
  std::ifstream input(file_path, std::ios::binary);
  if (!input.is_open()) {
    return false;
  }

  std::ostringstream oss;
  oss << input.rdbuf();
  body = oss.str();
  content_type = extension_content_type(relative);
  return true;
}

}  // namespace lan_monitor
