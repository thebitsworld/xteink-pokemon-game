# src/BluetoothInput.cpp on the SDK's BLE host and its fake radio. The file is copied so that its includes find the
# stand-ins here before the real headers beside it.
set(BLE_HOST ${REPO_ROOT}/freeink-sdk/libs/network/BleKeyboardHost)
configure_file(${REPO_ROOT}/src/BluetoothInput.cpp ${CMAKE_CURRENT_BINARY_DIR}/BluetoothInput.cpp COPYONLY)
configure_file(${REPO_ROOT}/src/BluetoothInput.h ${CMAKE_CURRENT_BINARY_DIR}/BluetoothInput.h COPYONLY)

add_executable(BluetoothInputTest
  BluetoothInputTest.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/BluetoothInput.cpp
  ${REPO_ROOT}/src/util/BluetoothTyping.cpp
  ${BLE_HOST}/src/BleKeyboardHost.cpp
  ${BLE_HOST}/src/HidKeymap.cpp
  ${BLE_HOST}/test/host/fake_ble.cpp
)

target_include_directories(BluetoothInputTest PRIVATE
  ${CMAKE_CURRENT_BINARY_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${BLE_HOST}/test/host/stubs
  ${BLE_HOST}/test/host
  ${BLE_HOST}/include
  ${BLE_HOST}/src
  ${REPO_ROOT}/src
)

target_compile_definitions(BluetoothInputTest PRIVATE
  CROSSINK_BLUETOOTH=1
  FREEINK_CAP_BLE_HID_HOST=1
)

find_package(Threads REQUIRED)
target_link_libraries(BluetoothInputTest PRIVATE
  crosspoint_test_common
  GTest::gtest
  Threads::Threads
)

gtest_discover_tests(BluetoothInputTest)
