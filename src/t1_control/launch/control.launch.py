from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch_ros.actions import Node
from launch.substitutions import LaunchConfiguration


def generate_launch_description():
    namespace = LaunchConfiguration("namespace")
    return LaunchDescription([
        DeclareLaunchArgument(
            "namespace",
            default_value="",
            description="Namespace for the control nodes.",
        ),
        Node(
            package="t1_control",
            executable="fwdkin_kdl",
            namespace=namespace,
        ),
        Node(
            package="t1_control",
            executable="trajectory_publisher",
            namespace=namespace,
        ),
        Node(
            package="t1_control",
            executable="controller",
            namespace=namespace,
        ),
    ])
