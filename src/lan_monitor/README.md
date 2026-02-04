# lan_monitor

`lan_monitor` snapshots the ROS 2 graph on a configurable interval and publishes structured as well as JSON summaries.

Phase 3 adds an optional embedded HTTP bridge and a minimal browser UI.

## Build

```bash
colcon build --packages-select lan_monitor
```

## Run

```bash
. install/setup.bash
ros2 run lan_monitor monitor_node --ros-args \
  -p poll_rate_hz:=2.0 \
  -p emit_json:=true \
  -p enable_http_bridge:=true
```

Open `http://127.0.0.1:8080/` to view the UI.

Parameters:

- `poll_rate_hz` (double, default `1.0`): frequency of graph scans.
- `snapshot_topic` (string, default `/lan_monitor/snapshot`): typed `lan_monitor/msg/NetworkSnapshot` topic.
- `emit_json` (bool, default `false`): also publish JSON snapshots to `json_topic`.
- `json_topic` (string, default `/lan_monitor/snapshot_json`): `std_msgs/msg/String` topic.
- `enable_http_bridge` (bool, default `false`): serve snapshot JSON and static web UI.
- `http_bind_address` (string, default `127.0.0.1`): address the server binds to.
- `http_port` (int, default `8080`): HTTP server port (`0` allows ephemeral port for tests).
- `http_snapshot_path` (string, default `/api/snapshot`): JSON API endpoint path.
- `web_root` (string, default package share `webui/`): static UI root directory.

## JSON Contract

See `src/lan_monitor/webui/CONTRACT.md`.

## Test

```bash
. install/setup.bash
colcon test --packages-select lan_monitor
colcon test-result --verbose
```
