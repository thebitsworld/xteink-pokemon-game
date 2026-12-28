add_executable(BookListFactsTest
  BookListFactsTest.cpp
)

target_include_directories(BookListFactsTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(BookListFactsTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(BookListFactsTest)

add_executable(LibraryBookStatesTest
  LibraryBookStatesTest.cpp
)

target_include_directories(LibraryBookStatesTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(LibraryBookStatesTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(LibraryBookStatesTest)
