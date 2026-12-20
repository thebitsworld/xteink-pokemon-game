add_executable(LanguageFontTest
  LanguageFontTest.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFontFamily.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)

target_include_directories(LanguageFontTest PRIVATE
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/Utf8
)

target_compile_definitions(LanguageFontTest PRIVATE
  LANGUAGE_FONT_ASSETS="${REPO_ROOT}/assets/language-fonts"
)

target_link_libraries(LanguageFontTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(LanguageFontTest)
