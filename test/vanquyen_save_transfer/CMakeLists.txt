add_executable(VanQuyenSaveTransferTest
  VanQuyenSaveTransferTest.cpp
  ${REPO_ROOT}/src/vanquyen/VanQuyenSaveTransfer.cpp
  ${REPO_ROOT}/src/vanquyen/VanQuyenService.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenGame.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenFormation.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenTower.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenDisciple.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenBattle.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenBiCanh.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenSect.cpp
  ${REPO_ROOT}/lib/VanQuyen/VanQuyenField.cpp
  ${REPO_ROOT}/lib/Pokemon/PokemonTracker.cpp
  ${REPO_ROOT}/lib/Desk/Lunar.cpp
)

target_include_directories(VanQuyenSaveTransferTest PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/stubs"
  "${REPO_ROOT}/test/pokemon_store/stubs"
  "${REPO_ROOT}/lib/VanQuyen"
  "${REPO_ROOT}/lib/Pokemon"
  "${REPO_ROOT}/lib/Desk"
  "${REPO_ROOT}/src"
)

target_compile_definitions(VanQuyenSaveTransferTest PRIVATE
  CROSSINK_ENABLE_POKEMON=1
  CROSSINK_ENABLE_VANQUYEN=1
)

target_link_libraries(VanQuyenSaveTransferTest PRIVATE
  crosspoint_test_common
)

add_test(NAME VanQuyenSaveTransferTest COMMAND VanQuyenSaveTransferTest)
