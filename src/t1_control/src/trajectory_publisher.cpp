#define _USE_MATH_DEFINES
#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <vector>

#include <rclcpp/rclcpp.hpp>
#include <geometry_msgs/msg/pose_stamped.hpp>
#include <geometry_msgs/msg/twist_stamped.hpp>
#include <kdl/path_line.hpp>
#include <kdl/rotational_interpolation_sa.hpp>
#include <kdl/trajectory_composite.hpp>
#include <kdl/trajectory_segment.hpp>
#include <kdl/trajectory_stationary.hpp>
#include <kdl/velocityprofile_trap.hpp>

class TrajectoryPublisher : public rclcpp::Node
{
public:
    TrajectoryPublisher() : Node("trajectory_publisher")
    {
        const double vc = 0.02;      // velocidade de cruzeiro [m/s]
        const double ac = 0.1;       // aceleração [m/s²]  -> tc = vc/ac = 0.2 s
        const double espera = 3.0;   // parado no waypoint 1 antes de começar [s]

        // roll = pi, pitch = 0, yaw = pi/2, constante em todo o caminho
        const KDL::Rotation R = KDL::Rotation::RPY(M_PI, 0.0, M_PI_2);

        const std::vector<KDL::Vector> wp = {
            { 0.04, 0.00, 0.0}, {-0.04, 0.00, 0.0},
            {-0.04, 0.01, 0.0}, { 0.04, 0.01, 0.0},
            { 0.04, 0.02, 0.0}, {-0.04, 0.02, 0.0},
            {-0.04, 0.03, 0.0}, { 0.04, 0.03, 0.0},
            { 0.04, 0.04, 0.0}, {-0.04, 0.04, 0.0}};

        trajectory_.Add(new KDL::Trajectory_Stationary(espera, KDL::Frame(R, wp[0])));

        // um segmento por trecho: cada trapézio começa e termina com v = 0
        for (size_t i = 0; i + 1 < wp.size(); i++)
        {
            auto path = new KDL::Path_Line(
                KDL::Frame(R, wp[i]), KDL::Frame(R, wp[i + 1]),
                new KDL::RotationalInterpolation_SingleAxis(), 0.01);
            auto profile = new KDL::VelocityProfile_Trap(vc, ac);
            profile->SetProfile(0.0, path->PathLength());
            trajectory_.Add(new KDL::Trajectory_Segment(path, profile));
        }

        posePub_  = create_publisher<geometry_msgs::msg::PoseStamped>("desired_pose", 10);
        twistPub_ = create_publisher<geometry_msgs::msg::TwistStamped>("desired_twist", 10);

        RCLCPP_INFO_STREAM(get_logger(), "Duracao total: " << trajectory_.Duration() << " s");

        t0_ = now();
        timer_ = create_wall_timer(std::chrono::milliseconds(10), [this]() { timerCB(); });
    }

private:
    void timerCB()
    {
        const rclcpp::Time agora = now();
        const double t = std::min((agora - t0_).seconds(), trajectory_.Duration());

        const KDL::Frame xd = trajectory_.Pos(t);
        const KDL::Twist vd = trajectory_.Vel(t);   // analítica, sem d/dt

        geometry_msgs::msg::PoseStamped pose;
        pose.header.stamp = agora;
        pose.header.frame_id = "deposition_frame";
        pose.pose.position.x = xd.p.x();
        pose.pose.position.y = xd.p.y();
        pose.pose.position.z = xd.p.z();
        xd.M.GetQuaternion(pose.pose.orientation.x, pose.pose.orientation.y,
                           pose.pose.orientation.z, pose.pose.orientation.w);

        geometry_msgs::msg::TwistStamped twist;
        twist.header = pose.header;                 // mesmo instante da pose
        twist.twist.linear.x = vd.vel.x();
        twist.twist.linear.y = vd.vel.y();
        twist.twist.linear.z = vd.vel.z();
        twist.twist.angular.x = vd.rot.x();
        twist.twist.angular.y = vd.rot.y();
        twist.twist.angular.z = vd.rot.z();

        posePub_->publish(pose);
        twistPub_->publish(twist);
    }

    KDL::Trajectory_Composite trajectory_;   // destrói os segmentos sozinha (p. 23)
    rclcpp::Time t0_;
    rclcpp::TimerBase::SharedPtr timer_;
    rclcpp::Publisher<geometry_msgs::msg::PoseStamped>::SharedPtr posePub_;
    rclcpp::Publisher<geometry_msgs::msg::TwistStamped>::SharedPtr twistPub_;
};

int main(int argc, char *argv[])
{
    rclcpp::init(argc, argv);
    rclcpp::spin(std::make_shared<TrajectoryPublisher>());
    rclcpp::shutdown();
    return 0;
}