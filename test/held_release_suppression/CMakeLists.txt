add_executable(HeldReleaseSuppressionTest
  HeldReleaseSuppressionTest.cpp
)

target_include_directories(HeldReleaseSuppressionTest PRIVATE
  ${REPO_ROOT}/src ${REPO_ROOT}/lib/hal
)

target_link_libraries(HeldReleaseSuppressionTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(HeldReleaseSuppressionTest)
