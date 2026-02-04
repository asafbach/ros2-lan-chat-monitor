# lan_chat

Simple ROS 2 package that streams stdin to a configurable publisher while echoing any subscribed messages.

## Build

```bash
colcon build --packages-select lan_chat
```

## Run

```bash
. install/setup.bash
ros2 run lan_chat chat_node --ros-args -p pub_topic:=/chat/out -p sub_topic:=/chat/in
```

Override topics or QoS via parameters as needed (e.g., `-p reliable:=false`).

## Test

```bash
. install/setup.bash
colcon test --packages-select lan_chat
colcon test-result --verbose
```

`chat_node_test` verifies parameter defaults and overrides; tests may skip in sandboxes that block DDS creation. `ament_xmllint` requires internet access to fetch ROS schemas.
