add_executable(AutoSyncTest AutoSyncTest.cpp)
target_include_directories(AutoSyncTest PRIVATE ${REPO_ROOT}/src/sync)
target_link_libraries(AutoSyncTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(AutoSyncTest)
