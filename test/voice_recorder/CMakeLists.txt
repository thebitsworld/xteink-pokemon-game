# The voice recorder's pure parts (lib/VoiceRecorder, PLAN 128): the WAV header and its repair, the writer, names, the
# sample queue.
add_executable(VoiceRecorderTest
  VoiceRecorderTest.cpp
  ${REPO_ROOT}/lib/VoiceRecorder/WavFile.cpp
  ${REPO_ROOT}/lib/VoiceRecorder/RecordingNames.cpp
)
target_include_directories(VoiceRecorderTest PRIVATE ${REPO_ROOT}/lib/VoiceRecorder)
target_link_libraries(VoiceRecorderTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(VoiceRecorderTest)
