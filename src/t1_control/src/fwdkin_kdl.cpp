#include <chrono>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>

#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/joint_state.hpp>
#include <std_msgs/msg/string.hpp>
#include <kdl/chainfksolverpos_recursive.hpp>
#include <kdl/frames.hpp>
#include <kdl/frames_io.hpp>
#include <kdl_parser/kdl_parser.hpp>
#include <geometry_msgs/msg/pose_stamped.hpp>

class FwdKinKdl : public rclcpp::Node
{
public:
    FwdKinKdl(const std::string &name);
    KDL::Frame getFrame(void) { return frame_; }

private:
    rclcpp::Subscription<sensor_msgs::msg::JointState>::SharedPtr jointStatesSubscriber_;

    KDL::Frame frame_;               // saída: pose da ferramenta
    KDL::JntArray jointPositions_;   // entrada: vetor q
    std::string robotDescription_;   // URDF em texto
    KDL::Chain chain_;               // o solver guarda referência: tem que ser membro
    std::unique_ptr<KDL::ChainFkSolverPos_recursive> fwdKinSolver_;
    
    // publisher 
    rclcpp::Publisher<geometry_msgs::msg::PoseStamped>::SharedPtr posePublisher_;

    void jointStatesCB(const sensor_msgs::msg::JointState::SharedPtr jointStates);
    void robotDescriptionCB(const std_msgs::msg::String::SharedPtr robotDescription);
};

FwdKinKdl::FwdKinKdl(const std::string &name) : Node(name), jointPositions_(0)
{
    // 1) recebe o URDF (transient_local: pega a mensagem já publicada)
    rclcpp::QoS qos(rclcpp::KeepLast(1));
    qos.transient_local();
    auto robotDescriptionSubscriber = create_subscription<std_msgs::msg::String>(
        "robot_description", qos,
        std::bind(&FwdKinKdl::robotDescriptionCB, this, std::placeholders::_1));
       
    while (rclcpp::ok() && robotDescription_.empty())
    {
        RCLCPP_WARN_STREAM_SKIPFIRST_THROTTLE(get_logger(), *get_clock(), 1000,
            "Waiting for robot model on /robot_description.");
        rclcpp::spin_some(get_node_base_interface());
        rclcpp::sleep_for(std::chrono::milliseconds(10));
    }
    if (robotDescription_.empty())
        throw std::runtime_error("Interrupted before receiving the URDF.");

    // 2) URDF -> árvore -> cadeia -> solver
    KDL::Tree tree;
    if (!kdl_parser::treeFromString(robotDescription_, tree))
        throw std::runtime_error("Failed to construct KDL tree.");

    if (!tree.getChain("deposition_frame", "torch_tcp", chain_))
        throw std::runtime_error("Failed to get chain from KDL tree.");

    fwdKinSolver_ = std::make_unique<KDL::ChainFkSolverPos_recursive>(chain_);
    jointPositions_.resize(chain_.getNrOfJoints());
    KDL::SetToZero(jointPositions_);

    // mostra as juntas na ordem em que a KDL as usa
    RCLCPP_INFO_STREAM(get_logger(), "Juntas na cadeia: " << chain_.getNrOfJoints());
    for (unsigned int k = 0; k < chain_.getNrOfSegments(); k++)
    {
        const KDL::Joint &jnt = chain_.getSegment(k).getJoint();
        if (jnt.getType() != KDL::Joint::Fixed)
            RCLCPP_INFO_STREAM(get_logger(), "  " << jnt.getName());
    }


    posePublisher_ = create_publisher<geometry_msgs::msg::PoseStamped>("tcp_pose", 10);


    // 3) só agora assina o /joint_states, com o solver já pronto
    jointStatesSubscriber_ = create_subscription<sensor_msgs::msg::JointState>(
        "joint_states", 100,
        std::bind(&FwdKinKdl::jointStatesCB, this, std::placeholders::_1));
}

// monta q casando pelo nome da junta e calcula a cinemática direta
void FwdKinKdl::jointStatesCB(const sensor_msgs::msg::JointState::SharedPtr jointStates)
{
    unsigned int j = 0;
    for (unsigned int k = 0; k < chain_.getNrOfSegments(); k++)
    {
        const KDL::Joint &jnt = chain_.getSegment(k).getJoint();
        if (jnt.getType() == KDL::Joint::Fixed) continue;

        for (size_t i = 0; i < jointStates->name.size() && i < jointStates->position.size(); i++)
        {
            if (jointStates->name[i] == jnt.getName())
            {
                jointPositions_(j) = jointStates->position[i];
                break;
            }
        }
        j++;
    }

        if (fwdKinSolver_->JntToCart(jointPositions_, frame_) < 0)
    {
        RCLCPP_ERROR_STREAM(get_logger(), "Failed to compute forward kinematics.");
        return;                                   // não publica pose inválida
    }

    geometry_msgs::msg::PoseStamped msg;
    msg.header.stamp = jointStates->header.stamp; // instante em que θ foi medido
    msg.header.frame_id = "deposition_frame";     // frame em que a pose está escrita

    msg.pose.position.x = frame_.p.x();
    msg.pose.position.y = frame_.p.y();
    msg.pose.position.z = frame_.p.z();

    frame_.M.GetQuaternion(msg.pose.orientation.x, msg.pose.orientation.y,
                           msg.pose.orientation.z, msg.pose.orientation.w);

    posePublisher_->publish(msg);
}

// guarda o texto do URDF
void FwdKinKdl::robotDescriptionCB(const std_msgs::msg::String::SharedPtr robotDescription)
{
    robotDescription_ = robotDescription->data;
}


int main(int argc, char *argv[])
{
    rclcpp::init(argc, argv);
    try
    {
        auto node = std::make_shared<FwdKinKdl>("fwdkin_kdl");  // construtor: URDF, cadeia e solver
        rclcpp::spin(node);                                     // fica aqui até o Ctrl+C
    }
    catch (const std::exception &e)
    {
        RCLCPP_FATAL_STREAM(rclcpp::get_logger("fwdkin_kdl"), e.what());
        rclcpp::shutdown();
        return 1;
    }
    rclcpp::shutdown();
    return 0;
}