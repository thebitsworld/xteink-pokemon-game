add_executable(SntpQueryTest
  SntpQueryTest.cpp
)

target_include_directories(SntpQueryTest PRIVATE
  ${REPO_ROOT}/lib/TrustedTime
)

target_link_libraries(SntpQueryTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(SntpQueryTest)
