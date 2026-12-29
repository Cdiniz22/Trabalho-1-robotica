import rclpy
from rclpy.node import Node

import numpy as np

from std_msgs.msg import String, Float64, Float64MultiArray
from sensor_msgs.msg import JointState
from geometry_msgs.msg import PoseStamped, TwistStamped
from scipy.spatial.transform import Rotation


class KinControl(Node):

    def __init__(self):
        super().__init__('kinematic_controller')
        self.publisher_ = self.create_publisher(Float64MultiArray, 'control_output', 10)
        
        self.joints_subscription = self.create_subscription(JointState, 'joint_states', self.jointstate_callback, 10)
        self.xd_subscription = self.create_subscription(PoseStamped, 'desired_pose', self.xd_callback, 10)
        self.x_dot_d_subscription = self.create_subscription(TwistStamped, 'desired_twist', self.x_dot_d_callback, 10)
        self.pose_subscription = self.create_subscription(PoseStamped, 'tcp_pose', self.tcp_pose_callback, 10)
        self.jac_subscription = self.create_subscription(Float64MultiArray, 'jacobian', self.jac_callback, 10)

        self.joint_positions = None
        self.joint_names = None
        self.jac = None
        self.pinv = None
        
        timer_period = 0.01  # seconds
        self.timer = self.create_timer(timer_period, self.timer_callback)
        self.u = None
        self.xd = None
        self.pose = None
        self.x_dot_d = None
        self.K = np.diag([15.0, 15.0, 15.0, 15.0, 15.0, 15.0])  # Ganho de controle

    def jointstate_callback(self, msg):
        self.joint_positions = list(msg.position)
        self.joint_names = list(msg.name)

    def xd_callback(self, msg):
        position = np.array([
        msg.pose.position.x,
        msg.pose.position.y,
        msg.pose.position.z
    ])
        quaternion = np.array([
            msg.pose.orientation.x,
            msg.pose.orientation.y,
            msg.pose.orientation.z,
            msg.pose.orientation.w
    ])
        #rpy = Rotation.from_quat(quaternion).as_euler('xyz')

        #self.xd = np.concatenate((position, rpy))
        self.xd = (position, Rotation.from_quat(quaternion))


    def x_dot_d_callback(self, msg):
        self.x_dot_d = np.array([
            msg.twist.linear.x,
            msg.twist.linear.y,
            msg.twist.linear.z,
            msg.twist.angular.x,
            msg.twist.angular.y,
            msg.twist.angular.z
        ])

    def tcp_pose_callback(self, msg):
        position = np.array([
            msg.pose.position.x,
            msg.pose.position.y,
            msg.pose.position.z
    ])
        quaternion = np.array([
            msg.pose.orientation.x,
            msg.pose.orientation.y,
            msg.pose.orientation.z,
            msg.pose.orientation.w
        ])

        #rpy = Rotation.from_quat(quaternion).as_euler('xyz')

        #self.pose = np.concatenate((position, rpy))
        self.pose = (position, Rotation.from_quat(quaternion))

    def jac_callback(self, msg):
        if len(msg.data) != 48:
            self.get_logger().warn(f'Esperado 48 elementos, recebido {len(msg.data)}')
            return

        self.jac = np.array(msg.data, dtype=np.float64).reshape((6, 8))

        # Pseudoinversa: resultado 8x3
        self.pinv = np.linalg.pinv(self.jac)
    
    def timer_callback(self):
        if (self.pinv is None or
            self.xd is None or
            self.pose is None or
            self.x_dot_d is None):
            return

        pd, Rd = self.xd
        p, R = self.pose
        e_position = pd - p
        #   Re * R = Rd   =>   Re = Rd * R^T   (expresso no frame da base)
        e_orientation  = (Rd * R.inv()).as_rotvec() 
        e = np.concatenate((e_position, e_orientation))
        self.u = self.pinv @ self.K @ e
        #self.u = self.pinv @ (self.x_dot_d + self.K @ e)

        self.get_logger().info(
        f'|ep|={np.linalg.norm(e_position):.4f} |eo|={np.linalg.norm(e_orientation):.4f}',
        throttle_duration_sec=0.5)

        msg = Float64MultiArray()
        msg.data = self.u.tolist()
        self.publisher_.publish(msg)
        


def main(args=None):
    rclpy.init(args=args)

    kinectic = KinControl()

    rclpy.spin(kinectic)

    kinectic.destroy_node()
    rclpy.shutdown()


if __name__ == '__main__':
    main()