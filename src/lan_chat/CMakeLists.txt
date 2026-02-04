cmake_minimum_required(VERSION 3.8)
project(lan_chat)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(std_msgs REQUIRED)

add_library(chat_node_lib SHARED src/chat_node.cpp)
target_include_directories(chat_node_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
ament_target_dependencies(chat_node_lib
  rclcpp
  std_msgs
)

add_executable(chat_node src/chat_node_main.cpp)
target_link_libraries(chat_node chat_node_lib)

install(TARGETS chat_node
  DESTINATION lib/${PROJECT_NAME}
)

install(TARGETS chat_node_lib
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
  RUNTIME DESTINATION bin
)

install(DIRECTORY include/
  DESTINATION include
)

ament_export_include_directories(include)
ament_export_libraries(chat_node_lib)
ament_export_dependencies(rclcpp std_msgs)


if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  find_package(ament_cmake_gtest REQUIRED)
  # the following line skips the linter which checks for copyrights
  # comment the line when a copyright and license is added to all source files
  set(ament_cmake_copyright_FOUND TRUE)
  # the following line skips cpplint (only works in a git repo)
  # comment the line when this package is in a git repo and when
  # a copyright and license is added to all source files
  set(ament_cmake_cpplint_FOUND TRUE)
  ament_lint_auto_find_test_dependencies()

  ament_add_gtest(chat_node_test test/chat_node_test.cpp)
  if(TARGET chat_node_test)
    target_link_libraries(chat_node_test chat_node_lib)
    ament_target_dependencies(chat_node_test rclcpp std_msgs)
  endif()
endif()

ament_package()
