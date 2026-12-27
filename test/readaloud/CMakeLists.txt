# Read aloud's pure helpers (third_party/ReadAloudText, from EchoPoint): the sentence splitter, the voice language
# and the speed plan. The tests come from EchoPoint's test/readaloud.
add_executable(ReadAloudTextTest
  ReadAloudTextTest.cpp
  ${REPO_ROOT}/third_party/ReadAloudText/ReadAloudText.cpp
)
target_include_directories(ReadAloudTextTest PRIVATE ${REPO_ROOT}/third_party/ReadAloudText)
target_link_libraries(ReadAloudTextTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(ReadAloudTextTest)

add_executable(ReadAloudSpeedTest ReadAloudSpeedTest.cpp)
target_include_directories(ReadAloudSpeedTest PRIVATE ${REPO_ROOT}/third_party/ReadAloudText)
target_link_libraries(ReadAloudSpeedTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(ReadAloudSpeedTest)

add_executable(ReadAloudScreenOffTest ReadAloudScreenOffTest.cpp)
target_include_directories(ReadAloudScreenOffTest PRIVATE ${REPO_ROOT}/src)
target_link_libraries(ReadAloudScreenOffTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(ReadAloudScreenOffTest)
