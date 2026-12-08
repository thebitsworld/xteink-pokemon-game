add_executable(UsbAudioTest
  test_usb_audio.cc
)

target_include_directories(UsbAudioTest PRIVATE
  ${REPO_ROOT}/lib/UsbAudio
)

add_test(NAME UsbAudioTest COMMAND UsbAudioTest)
