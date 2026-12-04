# I18nKeys.h is generated (a firmware build leaves a copy in lib/I18n, a fresh clone has none).
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(READER_MENU_I18N "${CMAKE_CURRENT_BINARY_DIR}/i18n")
file(MAKE_DIRECTORY ${READER_MENU_I18N})
add_custom_command(OUTPUT ${READER_MENU_I18N}/I18nKeys.h ${READER_MENU_I18N}/I18nStrings.h
  ${READER_MENU_I18N}/I18nStrings.cpp
  COMMAND ${Python3_EXECUTABLE} ${REPO_ROOT}/scripts/gen_i18n.py
    ${REPO_ROOT}/lib/I18n/translations ${READER_MENU_I18N}
  DEPENDS ${REPO_ROOT}/scripts/gen_i18n.py ${REPO_ROOT}/lib/I18n/translations/english.yaml
    ${REPO_ROOT}/lib/I18n/languages.json
  WORKING_DIRECTORY ${REPO_ROOT} VERBATIM)
add_custom_target(ReaderMenuI18nSchema DEPENDS ${READER_MENU_I18N}/I18nKeys.h)

add_executable(ReaderMenuItemsTest
  ReaderMenuItemsTest.cpp
  ${REPO_ROOT}/src/activities/reader/ReaderMenuItems.cpp
)
add_dependencies(ReaderMenuItemsTest ReaderMenuI18nSchema)

target_include_directories(ReaderMenuItemsTest PRIVATE
  ${READER_MENU_I18N}
  ${REPO_ROOT}/src
  ${REPO_ROOT}/lib/I18n
)

target_link_libraries(ReaderMenuItemsTest PRIVATE crosspoint_test_common)

add_test(NAME ReaderMenuItems COMMAND ReaderMenuItemsTest)
