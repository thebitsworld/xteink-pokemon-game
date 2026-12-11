add_executable(ComicTest
  ComicTest.cpp
  ${REPO_ROOT}/lib/Comic/Comic.cpp
)

target_include_directories(ComicTest PRIVATE
  ${REPO_ROOT}/lib/Comic
)

target_link_libraries(ComicTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ComicTest)
