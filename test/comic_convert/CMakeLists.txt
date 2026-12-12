add_executable(ComicConvertTest
  ComicConvertTest.cpp
  ${REPO_ROOT}/lib/Comic/Comic.cpp
  ${REPO_ROOT}/lib/Comic/ComicConvert.cpp
  ${REPO_ROOT}/lib/Xtc/Xtc/XtcParser.cpp
)
target_include_directories(ComicConvertTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../xtc_parser/stubs
  ${REPO_ROOT}/lib/Comic
  ${REPO_ROOT}/lib/Xtc/Xtc
  ${REPO_ROOT}/lib/Memory
)
target_link_libraries(ComicConvertTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(ComicConvertTest)
