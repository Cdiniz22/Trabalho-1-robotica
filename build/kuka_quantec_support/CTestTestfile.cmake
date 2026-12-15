# CMake generated Testfile for 
# Source directory: /home/diniz/t1_ws/src/kuka_robot_descriptions/kuka_quantec_support
# Build directory: /home/diniz/t1_ws/build/kuka_quantec_support
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test(test_test_kr_quantec.py "/usr/bin/python3" "-u" "/opt/ros/jazzy/share/ament_cmake_test/cmake/run_test.py" "/home/diniz/t1_ws/build/kuka_quantec_support/test_results/kuka_quantec_support/test_test_kr_quantec.py.xunit.xml" "--package-name" "kuka_quantec_support" "--output-file" "/home/diniz/t1_ws/build/kuka_quantec_support/launch_test/test_test_kr_quantec.py.txt" "--command" "/usr/bin/python3" "-m" "launch_testing.launch_test" "/home/diniz/t1_ws/src/kuka_robot_descriptions/kuka_quantec_support/test/test_kr_quantec.py" "--junit-xml=/home/diniz/t1_ws/build/kuka_quantec_support/test_results/kuka_quantec_support/test_test_kr_quantec.py.xunit.xml" "--package-name=kuka_quantec_support")
set_tests_properties(test_test_kr_quantec.py PROPERTIES  LABELS "launch_test" TIMEOUT "60" WORKING_DIRECTORY "/home/diniz/t1_ws/build/kuka_quantec_support" _BACKTRACE_TRIPLES "/opt/ros/jazzy/share/ament_cmake_test/cmake/ament_add_test.cmake;125;add_test;/opt/ros/jazzy/share/launch_testing_ament_cmake/cmake/add_launch_test.cmake;131;ament_add_test;/home/diniz/t1_ws/src/kuka_robot_descriptions/kuka_quantec_support/CMakeLists.txt;17;add_launch_test;/home/diniz/t1_ws/src/kuka_robot_descriptions/kuka_quantec_support/CMakeLists.txt;0;")
