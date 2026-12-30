# Not a test: measures the line breaks with hyphenation on (gaps, hyphens, time, memory), filled line by line against
# chosen over the paragraph, with the real renderer and fonts, and draws both side by side.
#   test/build/line_break_eval/LineBreakEval test/line_break_eval/texts [picture dir]
# The texts: Austen, Dickens, Melville, Jefferson, Shelley, Doyle; Kafka, Kant, Goethe (public domain); the Vietnamese one
# and the German one about the steamships were written for this.
# It counts calls by wrapping GNU mangled names.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  return()
endif()
find_package(ZLIB REQUIRED)
add_executable(LineBreakEval LineBreakEval.cpp
  ${REPO_ROOT}/lib/Epub/Epub/ParsedText.cpp
  ${REPO_ROOT}/lib/Epub/Epub/blocks/TextBlock.cpp
  ${REPO_ROOT}/lib/Epub/Epub/RuledLineLayout.cpp
  ${REPO_ROOT}/lib/Epub/Epub/hyphenation/Hyphenator.cpp
  ${REPO_ROOT}/lib/Epub/Epub/hyphenation/LanguageRegistry.cpp
  ${REPO_ROOT}/lib/Epub/Epub/hyphenation/LiangHyphenation.cpp
  ${REPO_ROOT}/lib/Epub/Epub/hyphenation/HyphenationCommon.cpp
  ${REPO_ROOT}/lib/GfxRenderer/GfxRenderer.cpp
  ${REPO_ROOT}/lib/GfxRenderer/Bitmap.cpp
  ${REPO_ROOT}/lib/GfxRenderer/BitmapHelpers.cpp
  ${REPO_ROOT}/lib/GfxRenderer/FontCacheManager.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFontFamily.cpp
  ${REPO_ROOT}/lib/InflateReader/InflateReader.cpp
  ${REPO_ROOT}/lib/EpdFont/FontDecompressor.cpp
  ${REPO_ROOT}/lib/EpdFont/SdCardFont.cpp
  ${REPO_ROOT}/lib/Memory/BuildScratch.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
  ${REPO_ROOT}/lib/MiniBidi/BidiUtils.cpp
  ${REPO_ROOT}/lib/MiniBidi/minibidi.c
  ${REPO_ROOT}/lib/uzlib/src/tinflate.c
  ${REPO_ROOT}/lib/uzlib/src/uzlib_checksums.c)
target_include_directories(LineBreakEval PRIVATE ../epub_grayscale/raster_stubs
  ${REPO_ROOT}/include
  ${REPO_ROOT}/freeink-sdk/libs/display/FreeInkDisplay/include
  ${REPO_ROOT}/lib/Epub ${REPO_ROOT}/lib/Epub/Epub ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/GfxRenderer ${REPO_ROOT}/lib/ScreenCalibration ../memory_policy/stubs
  ${REPO_ROOT}/lib/Memory ${REPO_ROOT}/lib/MemoryBudget ${REPO_ROOT}/lib/Serialization ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/MiniBidi ${REPO_ROOT}/lib/miniz/src ${REPO_ROOT}/lib/InflateReader ${REPO_ROOT}/lib/uzlib/src)
target_compile_definitions(LineBreakEval PRIVATE ARDUINO_ARCH_ESP32=1 CROSSINK_MEMORY_TEST=1
  CROSSINK_APP_CAP_TOUCH=0 CROSSINK_APP_CAP_USB_DRIVE=0)
target_link_libraries(LineBreakEval PRIVATE crosspoint_test_common ZLIB::ZLIB)
target_link_options(LineBreakEval PRIVATE
  -Wl,--wrap=_ZN10Hyphenator12breakOffsetsERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEb
  -Wl,--wrap=_ZNK11GfxRenderer15getTextAdvanceXEiPKcN13EpdFontFamily5StyleEja
  -Wl,--wrap=_ZNK11GfxRenderer15getSpaceAdvanceEijjN13EpdFontFamily5StyleE)
