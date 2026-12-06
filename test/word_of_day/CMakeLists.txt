# Word of the day on the sleep screen (lib/WordOfDay/WordOfDay.h).
add_executable(WordOfDayTest WordOfDayTest.cpp)
target_link_libraries(WordOfDayTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(WordOfDayTest)
