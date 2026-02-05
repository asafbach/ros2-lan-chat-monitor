# JSON Contract

HTTP endpoint: `GET /api/snapshot`

Response shape:

```json
{
  "stamp": 1738683632.123456,
  "nodes": ["/lan_monitor", "/chat_node"],
  "topics": [
    {
      "name": "/lan_chat/messages",
      "type": "std_msgs/msg/String",
      "reliability": "reliable",
      "durability": "volatile",
      "publishers": ["/chat_node"],
      "subscribers": ["/listener_node"]
    }
  ]
}
```

Notes:
- `stamp` is seconds as a floating-point UNIX timestamp from ROS time.
- `nodes` is a list of discovered node names.
- `topics` mirrors `lan_monitor/msg/TopicSummary` fields.
- Missing QoS fields are emitted as `"unknown"`.
