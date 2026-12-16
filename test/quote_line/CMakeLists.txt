# Today's Carousel quote lines, "quote — author" (src/util/QuoteLine.h, PLAN 183).
add_executable(QuoteLineTest QuoteLineTest.cpp)
target_include_directories(QuoteLineTest PRIVATE ${REPO_ROOT}/src)
target_link_libraries(QuoteLineTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(QuoteLineTest)
