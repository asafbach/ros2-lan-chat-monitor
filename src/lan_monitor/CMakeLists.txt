cmake_minimum_required(VERSION 3.8)
project(lan_monitor)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ament_cmake REQUIRED)
find_package(ament_index_cpp REQUIRED)
find_package(rclcpp REQUIRED)
find_package(std_msgs REQUIRED)
find_package(builtin_interfaces REQUIRED)
find_package(rosidl_default_generators REQUIRED)

set(msg_files
  "msg/TopicSummary.msg"
  "msg/NetworkSnapshot.msg"
)

rosidl_generate_interfaces(${PROJECT_NAME}
  ${msg_files}
  DEPENDENCIES builtin_interfaces
)

rosidl_get_typesupport_target(monitor_node_typesupport_target
  ${PROJECT_NAME} "rosidl_typesupport_cpp")

add_library(monitor_node_component SHARED
  src/monitor_node.cpp
  src/snapshot_http_server.cpp
  src/snapshot_httplib_http_server.cpp
  src/snapshot_http_server_factory.cpp
  src/snapshot_json_serializer.cpp
)
target_include_directories(monitor_node_component PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
ament_target_dependencies(monitor_node_component
  ament_index_cpp
  rclcpp
  std_msgs
)
target_link_libraries(monitor_node_component
  ${monitor_node_typesupport_target})

add_executable(monitor_node
  src/monitor_node_main.cpp
)
target_link_libraries(monitor_node monitor_node_component)
ament_target_dependencies(monitor_node rclcpp)

install(TARGETS
  monitor_node_component
  monitor_node
  DESTINATION lib/${PROJECT_NAME})

install(DIRECTORY include/
  DESTINATION include)

install(DIRECTORY msg
  DESTINATION share/${PROJECT_NAME}
)
install(DIRECTORY webui
  DESTINATION share/${PROJECT_NAME}
)

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(monitor_node_test test/monitor_node_test.cpp)
  if(TARGET monitor_node_test)
    target_link_libraries(monitor_node_test monitor_node_component)
    ament_target_dependencies(monitor_node_test rclcpp)
    target_link_libraries(monitor_node_test
      ${monitor_node_typesupport_target})
  endif()
endif()

ament_export_dependencies(rosidl_default_runtime)
ament_package()
