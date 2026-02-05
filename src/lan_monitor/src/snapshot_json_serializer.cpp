#include "lan_monitor/snapshot_json_serializer.hpp"

#include <iomanip>
#include <sstream>

namespace lan_monitor
{

std::string SnapshotJsonSerializer::to_json(const lan_monitor::msg::NetworkSnapshot & snapshot)
{
  // Manual JSON assembly avoids adding a heavyweight JSON dependency in this phase.
  std::ostringstream oss;
  oss << "{";
  const double stamp_seconds = snapshot.stamp.sec +
    static_cast<double>(snapshot.stamp.nanosec) * 1e-9;
  oss << "\"stamp\":" << std::fixed << std::setprecision(6) << stamp_seconds << ",";

  oss << "\"nodes\":[";
  for (size_t i = 0; i < snapshot.node_names.size(); ++i) {
    if (i > 0) {
      oss << ",";
    }
    oss << "\"" << json_escape(snapshot.node_names[i]) << "\"";
  }
  oss << "],";

  oss << "\"topics\":[";
  for (size_t i = 0; i < snapshot.topics.size(); ++i) {
    const auto & topic = snapshot.topics[i];
    if (i > 0) {
      oss << ",";
    }
    oss << "{";
    oss << "\"name\":\"" << json_escape(topic.name) << "\",";
    oss << "\"type\":\"" << json_escape(topic.type) << "\",";
    oss << "\"reliability\":\"" << json_escape(topic.reliability) << "\",";
    oss << "\"durability\":\"" << json_escape(topic.durability) << "\",";

    oss << "\"publishers\":[";
    for (size_t j = 0; j < topic.publishers.size(); ++j) {
      if (j > 0) {
        oss << ",";
      }
      oss << "\"" << json_escape(topic.publishers[j]) << "\"";
    }
    oss << "],";

    oss << "\"subscribers\":[";
    for (size_t j = 0; j < topic.subscribers.size(); ++j) {
      if (j > 0) {
        oss << ",";
      }
      oss << "\"" << json_escape(topic.subscribers[j]) << "\"";
    }
    oss << "]";

    oss << "}";
  }
  oss << "]";
  oss << "}";
  return oss.str();
}

std::string SnapshotJsonSerializer::json_escape(const std::string & input)
{
  // Escape characters that would break JSON string syntax.
  std::ostringstream oss;
  for (const auto ch : input) {
    switch (ch) {
      case '"':
        oss << "\\\"";
        break;
      case '\\':
        oss << "\\\\";
        break;
      case '\b':
        oss << "\\b";
        break;
      case '\f':
        oss << "\\f";
        break;
      case '\n':
        oss << "\\n";
        break;
      case '\r':
        oss << "\\r";
        break;
      case '\t':
        oss << "\\t";
        break;
      default:
        if (static_cast<unsigned char>(ch) < 0x20) {
          oss << "\\u"
              << std::hex << std::setw(4) << std::setfill('0')
              << static_cast<int>(static_cast<unsigned char>(ch));
        } else {
          oss << ch;
        }
    }
  }
  return oss.str();
}

}  // namespace lan_monitor
