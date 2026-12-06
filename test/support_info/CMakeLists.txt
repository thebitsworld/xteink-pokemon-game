add_executable(SupportInfoTest SupportInfoTest.cpp ${REPO_ROOT}/lib/SupportInfo/SupportInfo.cpp)
target_include_directories(SupportInfoTest PRIVATE ${REPO_ROOT}/lib/SupportInfo ${REPO_ROOT}/lib/DeviceInfo)
target_link_libraries(SupportInfoTest PRIVATE crosspoint_test_common GTest::gtest_main ArduinoJson)
gtest_discover_tests(SupportInfoTest)

# The About page's "Report an issue" link (lib/SupportInfo/IssueLink.h).
add_executable(IssueLinkTest IssueLinkTest.cpp)
target_include_directories(IssueLinkTest PRIVATE ${REPO_ROOT}/lib/SupportInfo)
target_link_libraries(IssueLinkTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(IssueLinkTest)
