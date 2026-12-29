from launch import LaunchDescription
from launch_ros.actions import Node


def generate_launch_description():
    return LaunchDescription([
        Node(package='t1_control', executable='fwdkin_kdl', output='screen'),
        Node(package='controlador', executable='jacobian_node', output='screen'),
        Node(package='controlador', executable='kinematic_controller', output='screen'),
    ])