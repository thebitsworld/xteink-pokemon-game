add_executable(ChargingLayoutTest
  ChargingLayoutTest.cpp
)

target_include_directories(ChargingLayoutTest PRIVATE
  ${REPO_ROOT}/src/util
)

target_link_libraries(ChargingLayoutTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ChargingLayoutTest)
