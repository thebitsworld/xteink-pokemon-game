add_executable(VanQuyenGameTest
  VanQuyenGameTest.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenGame.cpp
)

target_include_directories(VanQuyenGameTest PRIVATE ${REPO_ROOT}/lib/VanQuyen)
target_compile_definitions(VanQuyenGameTest PRIVATE CROSSINK_ENABLE_VANQUYEN=1)

target_link_libraries(VanQuyenGameTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

add_test(NAME VanQuyenGameTest COMMAND VanQuyenGameTest)
