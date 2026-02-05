#ifndef LAN_MONITOR__SNAPSHOT_JSON_SERIALIZER_HPP_
#define LAN_MONITOR__SNAPSHOT_JSON_SERIALIZER_HPP_

#include <string>

#include "lan_monitor/msg/network_snapshot.hpp"

namespace lan_monitor
{

/// Converts NetworkSnapshot messages into the JSON contract expected by the UI.
class SnapshotJsonSerializer
{
public:
  /// Serialize a snapshot into stable JSON field names/order.
  static std::string to_json(const lan_monitor::msg::NetworkSnapshot & snapshot);

private:
  /// Escape control characters and quotes for JSON-safe strings.
  static std::string json_escape(const std::string & input);
};

}  // namespace lan_monitor

#endif  // LAN_MONITOR__SNAPSHOT_JSON_SERIALIZER_HPP_
