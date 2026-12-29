
import rclpy

from rclpy.node import Node
from rclpy.qos import QoSProfile, ReliabilityPolicy, DurabilityPolicy

import PyKDL

from sensor_msgs.msg import JointState
from std_msgs.msg import Float64MultiArray
from std_msgs.msg import MultiArrayDimension
from std_msgs.msg import String

from .urdf_to_kdl import create_kdl_chain


class JacobianNode(Node):

    def __init__(self):

        super().__init__('jacobian_node')

        # --------------------------------------------------
        # PARÂMETROS
        # --------------------------------------------------

        self.declare_parameter('base_link', 'deposition_frame')
        self.declare_parameter('tip_link', 'torch_tcp')

        self.base_link = self.get_parameter('base_link').value
        self.tip_link = self.get_parameter('tip_link').value

        # --------------------------------------------------
        # VARIÁVEIS KDL
        # --------------------------------------------------

        self.tree = None
        self.chain = None
        self.joint_names = None
        self.num_joints = 0

        self.q = None
        self.jacobian = None
        self.jac_solver = None

        # --------------------------------------------------
        # ROS 2 PUBLISHER E SUBSCRIBERS
        # --------------------------------------------------

        # QoS para receber descrição publicada com transient_local
        description_qos = QoSProfile(
            depth=1,
            reliability=ReliabilityPolicy.RELIABLE,
            durability=DurabilityPolicy.TRANSIENT_LOCAL
        )

        self.description_sub = self.create_subscription(
            String,
            '/robot_description',
            self.description_callback,
            description_qos
        )

        self.joint_sub = self.create_subscription(
            JointState,
            '/joint_states',
            self.joint_callback,
            10
        )

        self.jacobian_pub = self.create_publisher(
            Float64MultiArray,
            '/jacobian',
            10
        )

        self.get_logger().info(
            'Aguardando robot_description...'
        )

    # ======================================================
    # CALLBACK ROBOT DESCRIPTION
    # ======================================================

    def description_callback(self, msg: String):

        # Evitar reconstruir a cadeia caso já esteja pronta
        if self.chain is not None:
            return

        robot_description = msg.data

        if not robot_description:
            self.get_logger().warning(
                'Robot description recebida está vazia!'
            )
            return

        try:

            # --------------------------------------------------
            # CONSTRUÇÃO DA KDL TREE E CHAIN
            # --------------------------------------------------

            self.tree, self.chain, self.joint_names = (
                create_kdl_chain(
                    robot_description,
                    self.base_link,
                    self.tip_link
                )
            )

            self.num_joints = self.chain.getNrOfJoints()

            self.get_logger().info(
                f'KDL Tree: {self.tree.getNrOfSegments()} segmentos'
            )

            self.get_logger().info(
                f'KDL Chain: {self.num_joints} juntas'
            )

            self.get_logger().info(
                f'Juntas: {self.joint_names}'
            )

            # --------------------------------------------------
            # SOLVER E ESTRUTURAS KDL
            # --------------------------------------------------

            self.q = PyKDL.JntArray(self.num_joints)

            self.jacobian = PyKDL.Jacobian(self.num_joints)

            self.jac_solver = PyKDL.ChainJntToJacSolver(
                self.chain
            )

            self.get_logger().info(
                'Robot description processada! Jacobian Node pronto.'
            )

        except Exception as e:

            self.get_logger().error(
                f'Erro ao construir cadeia KDL: {e}'
            )

    # ======================================================
    # CALLBACK JOINT STATES
    # ======================================================

    def joint_callback(self, msg: JointState):

        # Aguardar a construção da cadeia KDL
        if self.chain is None:
            return

        # Criar associação nome -> posição
        joint_positions = dict(
            zip(msg.name, msg.position)
        )

        # Verificar se todas as juntas estão disponíveis
        missing_joints = [
            name for name in self.joint_names
            if name not in joint_positions
        ]

        if missing_joints:

            self.get_logger().warning(
                f'Juntas ausentes: {missing_joints}'
            )

            return

        # Preencher vetor de posições na ordem da KDL Chain
        for i, name in enumerate(self.joint_names):

            self.q[i] = joint_positions[name]

        # --------------------------------------------------
        # CALCULAR JACOBIANO
        # --------------------------------------------------

        result = self.jac_solver.JntToJac(
            self.q,
            self.jacobian
        )

        if result < 0:

            self.get_logger().error(
                f'Erro no cálculo do Jacobiano: {result}'
            )

            return

        # --------------------------------------------------
        # PUBLICAR JACOBIANO
        # --------------------------------------------------

        msg_out = Float64MultiArray()

        msg_out.layout.dim = [
            MultiArrayDimension(
                label='rows',
                size=6,
                stride=6 * self.num_joints
            ),
            MultiArrayDimension(
                label='columns',
                size=self.num_joints,
                stride=self.num_joints
            )
        ]

        msg_out.layout.data_offset = 0

        # Converter matriz KDL para array linear
        for row in range(6):

            for col in range(self.num_joints):

                msg_out.data.append(
                    float(self.jacobian[row, col])
                )

        self.jacobian_pub.publish(msg_out)


def main(args=None):

    rclpy.init(args=args)

    node = JacobianNode()

    try:
        rclpy.spin(node)

    except KeyboardInterrupt:
        pass

    finally:
        node.destroy_node()
        rclpy.shutdown()


if __name__ == '__main__':
    main()
