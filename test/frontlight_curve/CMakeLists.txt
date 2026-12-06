# The frontlight's percent -> duty mapping (freeink-sdk FrontlightManager/include/FrontlightCurve.h).
add_executable(FrontlightCurveTest FrontlightCurveTest.cpp)
target_include_directories(FrontlightCurveTest PRIVATE ${REPO_ROOT}/freeink-sdk/libs/hardware/FrontlightManager/include)
target_link_libraries(FrontlightCurveTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(FrontlightCurveTest)
