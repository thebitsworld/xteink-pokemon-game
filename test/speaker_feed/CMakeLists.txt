add_executable(SpeakerFeedTest
  SpeakerFeedTest.cpp
)

target_include_directories(SpeakerFeedTest PRIVATE
  ${REPO_ROOT}/src/audio
)

target_link_libraries(SpeakerFeedTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(SpeakerFeedTest)
