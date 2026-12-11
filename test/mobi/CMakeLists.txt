add_executable(MobiTest
  MobiTest.cpp
  ${REPO_ROOT}/lib/Mobi/MobiFormat.cpp
  ${REPO_ROOT}/lib/Mobi/MobiHtml.cpp
  ${REPO_ROOT}/lib/Mobi/MobiEpub.cpp
  ${REPO_ROOT}/lib/expat/xmlparse.c
  ${REPO_ROOT}/lib/expat/xmlrole.c
  ${REPO_ROOT}/lib/expat/xmltok.c
)

target_include_directories(MobiTest PRIVATE
  ${REPO_ROOT}/lib/Mobi
  ${REPO_ROOT}/lib/expat
)

target_compile_definitions(MobiTest PRIVATE
  XML_CONTEXT_BYTES=0
  XML_GE=0
)

target_link_libraries(MobiTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(MobiTest)
