# ROS 2 LAN Communication Workspace

A ROS 2 workspace with two C++20 packages for local-network communication demos:

- `lan_chat`: terminal chat node for publishing/subscribing text messages.
- `lan_monitor`: monitor node that summarizes ROS graph/topic activity.

## Packages

- `src/lan_chat`
- `src/lan_monitor`

## Quick Start

```bash
colcon build --packages-select lan_chat lan_monitor
. install/setup.bash
```

Run:

```bash
ros2 run lan_chat chat_node
ros2 run lan_monitor monitor_node
```

## Tests

```bash
colcon test --packages-select lan_chat lan_monitor
colcon test-result --verbose
```
