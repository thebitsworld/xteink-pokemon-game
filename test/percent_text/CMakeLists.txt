add_executable(PercentTextTest PercentTextTest.cpp)
target_include_directories(PercentTextTest PRIVATE ${REPO_ROOT}/src)
target_link_libraries(PercentTextTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(PercentTextTest)
