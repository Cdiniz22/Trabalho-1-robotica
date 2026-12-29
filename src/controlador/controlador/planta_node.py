import math

import rclpy

from rclpy.node import Node
from rclpy.qos import QoSProfile, ReliabilityPolicy, DurabilityPolicy

import PyKDL

from sensor_msgs.msg import JointState
from std_msgs.msg import Float64MultiArray
from std_msgs.msg import String

from .urdf_to_kdl import create_kdl_chain

class Planta(Node):
    
    def __init__(self):
        super().__init__('planta_node')

        
        # --------------------------------------------------
        # PARÂMETROS
        # --------------------------------------------------
        self.declare_parameter('Ts', 0.01)
        self.Ts = self.get_parameter('Ts').value

        self.joint_names = [
            'dkp_joint_2', 'dkp_joint_1',
            'joint_1', 'joint_2', 'joint_3',
            'joint_4', 'joint_5', 'joint_6',
        ]



        self.q = None
        self.u = [0.0] * 8

        
        # --------------------------------------------------
        # ROS 2 PUBLISHER E SUBSCRIBERS
        # --------------------------------------------------

        description_qos = QoSProfile(
            depth=1,
            reliability=ReliabilityPolicy.RELIABLE,
            durability=DurabilityPolicy.TRANSIENT_LOCAL
        )

        self.description_sub = self.create_subscription(
            String, '/robot_description',
            self.description_callback, description_qos
        )

        self.control_sub = self.create_subscription(
            Float64MultiArray,
            '/control_output',
            self.control_callback,
            10
        )

        self.joint_pub = self.create_publisher(
            JointState,
            '/joint_states',
            10
        )
        self.timer = self.create_timer(
            self.Ts, 
            self.timer_callback
        )


    # ======================================================
    # POSIÇÃO INICIAL
    # ======================================================
    def calcular_q0(self, urdf):
        #Juntas que põem a tocha no waypoint 1, com a mesa em zero.
        _, chain_mesa, _ = create_kdl_chain(
            urdf, 'base_link', 'deposition_frame')
        _, chain_robo, _ = create_kdl_chain(
            urdf, 'base_link', 'torch_tcp')

        # Cinemática direta da mesa: T(base -> F_de)
        fk_mesa = PyKDL.ChainFkSolverPos_recursive(chain_mesa)
        q_mesa = PyKDL.JntArray(chain_mesa.getNrOfJoints())
        T_base_de = PyKDL.Frame()
        if fk_mesa.JntToCart(q_mesa, T_base_de) < 0:
            self.get_logger().error('Falha na cinemática direta da mesa')
            return None

        # Waypoint 1: T(F_de -> tocha)
        T_de_wp1 = PyKDL.Frame(
            PyKDL.Rotation.RPY(math.pi, 0.0, math.pi / 2),
            PyKDL.Vector(0.04, 0.0, 0.0))

        # Alvo: T(base -> tocha)
        T_alvo = T_base_de * T_de_wp1

        # Cinemática inversa das 6 juntas do robô
        n = chain_robo.getNrOfJoints()
        chute = PyKDL.JntArray(n)
        for i, valor in enumerate([0.0, -1.57, 1.57, 0.0, 1.57, 0.0]):
            chute[i] = valor

        ik = PyKDL.ChainIkSolverPos_LMA(chain_robo)
        q_robo = PyKDL.JntArray(n)
        erro = ik.CartToJnt(chute, T_alvo, q_robo)
        if erro < 0:
            self.get_logger().error(f'Cinemática inversa falhou: {erro}')
            return None

        return [0.0, 0.0] + [q_robo[i] for i in range(n)]



    # ======================================================
    # CALLBACKs
    # ======================================================

    def description_callback(self, msg):
        if self.q is not None:
            return

        self.q = self.calcular_q0(msg.data)
        if self.q is not None:
            self.get_logger().info(f'q0 = {[round(v, 4) for v in self.q]}')

    def timer_callback(self):
        if self.q is None:
            return

        # Euler explícito com u constante entre amostras (ZOH):
        # q[k+1] = q[k] + Ts * u[k]
        for i in range(8):
            self.q[i] = self.q[i] + self.Ts * self.u[i]

        msg = JointState()
        msg.header.stamp = self.get_clock().now().to_msg()
        msg.name = self.joint_names
        msg.position = self.q
        self.joint_pub.publish(msg)


    def control_callback(self, msg):
        if len(msg.data) != 8:
            self.get_logger().warn(f'u com tamanho {len(msg.data)}, esperado 8')
            return

        self.u = list(msg.data)



def main(args=None):
    rclpy.init(args=args)
    node = Planta()
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass
    finally:
        node.destroy_node()
        rclpy.try_shutdown()


if __name__ == '__main__':
    main()