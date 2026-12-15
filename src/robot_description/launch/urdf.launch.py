from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch_ros.actions import Node
from launch.substitutions import Command, LaunchConfiguration
from launch_ros.substitutions import FindPackageShare

def generate_launch_description():
    xacro_file = FindPackageShare('robot_description_package').find('robot_description') + '/urdf/kinova.urdf'

    robot_description = Command(['xacro ', xacro_file])

    return LaunchDescription([
        DeclareLaunchArgument('namespace', default_value = ''),
        Node(
            package = 'robot_state_publisher',
            executable = 'robot_state_publisher',
            parameters = [
                {'robot_description': robot_description}
            ],
            namespace = LaunchConfiguration('namespace'),
#            remappings = [
#                ('/tf', 'tf'),
#                ('/tf_static', 'tf_static')
#            ]
        )
    ])
