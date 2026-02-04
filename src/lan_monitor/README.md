# lan_monitor

`lan_monitor` snapshots the ROS 2 graph on a configurable interval and publishes structured as well as JSON summaries that a browser UI can consume later.

## Build

```bash
colcon build --packages-select lan_monitor
```

## Run

```bash
. install/setup.bash
ros2 run lan_monitor monitor_node --ros-args \
  -p poll_rate_hz:=2.0 \
  -p emit_json:=true
```

Parameters:

- `poll_rate_hz` (double, default `1.0`): frequency of graph scans.
- `snapshot_topic` (string, default `/lan_monitor/snapshot`): typed `lan_monitor/msg/NetworkSnapshot` topic.
- `emit_json` (bool, default `false`): also publish JSON snapshots for web clients.
- `json_topic` (string, default `/lan_monitor/snapshot_json`): `std_msgs/msg/String` topic for JSON payloads.

## Test

```bash
. install/setup.bash
colcon test --packages-select lan_monitor
colcon test-result --verbose
```
