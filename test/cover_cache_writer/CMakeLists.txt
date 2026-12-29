add_executable(CoverCacheWriterTest CoverCacheWriterTest.cpp)
target_include_directories(CoverCacheWriterTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/test/pxc_v2/stubs
  ${REPO_ROOT}/lib/FsHelpers
)
target_link_libraries(CoverCacheWriterTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(CoverCacheWriterTest)
