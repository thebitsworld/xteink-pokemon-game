add_executable(VanQuyenGameTest
  VanQuyenGameTest.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenGame.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenFormation.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenTower.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenDisciple.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenBattle.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenBiCanh.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenSect.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenField.cpp
)

target_include_directories(VanQuyenGameTest PRIVATE ${REPO_ROOT}/lib/VanQuyen)
target_compile_definitions(VanQuyenGameTest PRIVATE CROSSINK_ENABLE_VANQUYEN=1)

target_link_libraries(VanQuyenGameTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

add_test(NAME VanQuyenGameTest COMMAND VanQuyenGameTest)

# Not a test: prints how long each realm takes on the game rules (see VanQuyenPace.cpp).
add_executable(VanQuyenPace
  VanQuyenPace.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenGame.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenFormation.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenTower.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenDisciple.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenBattle.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenBiCanh.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenSect.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenField.cpp
  ${REPO_ROOT}/lib/Desk/Lunar.cpp
)
target_include_directories(VanQuyenPace PRIVATE ${REPO_ROOT}/lib/VanQuyen ${REPO_ROOT}/lib/Desk)
target_compile_definitions(VanQuyenPace PRIVATE CROSSINK_ENABLE_VANQUYEN=1)
target_link_libraries(VanQuyenPace PRIVATE crosspoint_test_common)
