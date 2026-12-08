add_executable(ReaderNotesTest
  ReaderNotesTest.cpp
  ${REPO_ROOT}/lib/ReaderNotes/ReaderNotes.cpp
)
target_include_directories(ReaderNotesTest PRIVATE ${REPO_ROOT}/lib/ReaderNotes)
target_link_libraries(ReaderNotesTest PRIVATE GTest::gtest_main)
gtest_discover_tests(ReaderNotesTest)
