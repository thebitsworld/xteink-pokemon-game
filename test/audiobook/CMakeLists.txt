# The audiobook player's pure parts (lib/Audiobook): the saved places file, labels, the MP3 frame reader and the ID3 tags.
add_executable(AudiobookTest
  AudiobookTest.cpp
  ${REPO_ROOT}/lib/Audiobook/AudiobookProgress.cpp
  ${REPO_ROOT}/lib/Audiobook/AudioByteSource.cpp
  ${REPO_ROOT}/lib/Audiobook/Mp3Reader.cpp
  ${REPO_ROOT}/lib/Audiobook/Id3Tags.cpp
)
target_include_directories(AudiobookTest PRIVATE ${REPO_ROOT}/lib/Audiobook)
target_link_libraries(AudiobookTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(AudiobookTest)
