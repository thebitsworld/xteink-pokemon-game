add_executable(BookTextSearchTest
  BookTextSearchTest.cpp
  FootnoteTextTest.cpp
  ${REPO_ROOT}/lib/BookSearch/BookTextSearch.cpp
  ${REPO_ROOT}/lib/BookSearch/FootnoteText.cpp
  ${REPO_ROOT}/lib/LibraryIndex/LibraryText.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
  ${REPO_ROOT}/lib/Epub/Epub/htmlEntities.cpp
)

target_include_directories(BookTextSearchTest PRIVATE
  ${REPO_ROOT}/lib/BookSearch
  ${REPO_ROOT}/lib/LibraryIndex
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/Epub
)

target_link_libraries(BookTextSearchTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(BookTextSearchTest)
