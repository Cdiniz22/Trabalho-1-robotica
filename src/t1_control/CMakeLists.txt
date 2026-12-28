cmake_minimum_required(VERSION 3.8)
project(t1_control)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(tf2 REQUIRED)
find_package(tf2_ros REQUIRED)
find_package(orocos_kdl_vendor REQUIRED)
find_package(orocos_kdl REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(std_msgs REQUIRED)
find_package(kdl_parser REQUIRED)
find_package(urdf REQUIRED)


add_executable(tf2_kdl src/tf2_kdl.cpp)


ament_target_dependencies(tf2_kdl
  rclcpp
  geometry_msgs
  tf2
  tf2_ros
)
target_link_libraries(tf2_kdl orocos-kdl)


add_executable(fwdkin_kdl src/fwdkin_kdl.cpp)
ament_target_dependencies(fwdkin_kdl rclcpp sensor_msgs std_msgs geometry_msgs kdl_parser)
target_link_libraries(fwdkin_kdl orocos-kdl)

add_executable(trajectory_publisher src/trajectory_publisher.cpp)
ament_target_dependencies(trajectory_publisher rclcpp geometry_msgs)
target_link_libraries(trajectory_publisher orocos-kdl)

add_executable(controller src/controller.cpp)
ament_target_dependencies(controller rclcpp geometry_msgs sensor_msgs std_msgs kdl_parser urdf)
target_link_libraries(controller orocos-kdl)


install(TARGETS tf2_kdl fwdkin_kdl trajectory_publisher controller
  DESTINATION lib/${PROJECT_NAME}
)

install(
  DIRECTORY launch
  DESTINATION share/${PROJECT_NAME}
)



if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  # the following line skips the linter which checks for copyrights
  # comment the line when a copyright and license is added to all source files
  set(ament_cmake_copyright_FOUND TRUE)
  # the following line skips cpplint (only works in a git repo)
  # comment the line when this package is in a git repo and when
  # a copyright and license is added to all source files
  set(ament_cmake_cpplint_FOUND TRUE)
  ament_lint_auto_find_test_dependencies()
endif()

ament_package()
