add_executable(BluetoothTypingTest
  BluetoothTypingTest.cpp
  ${REPO_ROOT}/src/util/BluetoothTyping.cpp
)

target_include_directories(BluetoothTypingTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(BluetoothTypingTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(BluetoothTypingTest)
