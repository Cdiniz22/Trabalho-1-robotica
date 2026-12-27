#include <rclcpp/rclcpp.hpp>
#include <geometry_msgs/msg/transform_stamped.hpp>
#include <tf2_ros/buffer.h>
#include <tf2_ros/transform_listener.h>
#include <kdl/frames.hpp>
#include <kdl/frames_io.hpp>

int main(int argc,char* argv[])
{
rclcpp::init(argc,argv);
rclcpp::Node tf2Kdl("tf2_kdl");
if(argc != 3)
{
RCLCPP_ERROR_STREAM(tf2Kdl.get_logger(),"Usage:tf2_kdl base_frame frame id\n");
return -1;
}
tf2_ros::Buffer tfBuffer(tf2Kdl.get_clock());
tf2_ros::TransformListener tfListener(tfBuffer);
rclcpp::Rate loop(10);
while(rclcpp::ok())
{
geometry_msgs::msg::TransformStamped tfStamped;
try
{
tfStamped=tfBuffer.lookupTransform(argv[1],argv[2],
tf2::timeFromSec(0.0),tf2::durationFromSec(5.0)); //time−out is optional
}
catch(tf2::TransformException &ex)
{
RCLCPP_WARN_STREAM(tf2Kdl.get_logger(),ex.what());
continue;
}

KDL::Frame frame(
KDL::Rotation::Quaternion(tfStamped.transform.rotation.x,
tfStamped.transform.rotation.y,
tfStamped.transform.rotation.z,
tfStamped.transform.rotation.w),
KDL::Vector(tfStamped.transform.translation.x,
tfStamped.transform.translation.y,
tfStamped.transform.translation.z));
RCLCPP_INFO_STREAM(tf2Kdl.get_logger(),"Frame:\n" <<
frame << std::endl);
rclcpp::spin_some(tf2Kdl.get_node_base_interface());
loop.sleep();
}
return 0;
}