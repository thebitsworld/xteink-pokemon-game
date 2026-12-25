find_package(OpenSSL REQUIRED)
add_executable(FirmwareFlashIntegrityTest
  FirmwareFlashIntegrityTest.cpp
  ${REPO_ROOT}/src/network/FirmwareBoardTag.cpp
  ${REPO_ROOT}/src/network/FirmwareFlasher.cpp
)
target_include_directories(FirmwareFlashIntegrityTest PRIVATE
  stubs
  ${REPO_ROOT}/test/ota_boot_switch/stubs
  ${REPO_ROOT}/src/network
)
target_compile_definitions(FirmwareFlashIntegrityTest PRIVATE FREEINK_DEVICE_X3=1)
target_compile_options(FirmwareFlashIntegrityTest PRIVATE -Wno-deprecated-declarations
  -fsanitize=address,undefined -fno-omit-frame-pointer)
target_link_options(FirmwareFlashIntegrityTest PRIVATE -fsanitize=address,undefined)
target_link_libraries(FirmwareFlashIntegrityTest PRIVATE crosspoint_test_common GTest::gtest_main OpenSSL::Crypto)
gtest_discover_tests(FirmwareFlashIntegrityTest PROPERTIES ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
