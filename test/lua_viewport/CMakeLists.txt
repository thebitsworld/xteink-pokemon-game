# The Lua app view (src/activities/apps/lua/LuaViewport.h, PLAN 134): touches into app coordinates, centred text.
add_executable(LuaViewportTest LuaViewportTest.cpp)
target_include_directories(LuaViewportTest PRIVATE ${REPO_ROOT}/src/activities/apps/lua)
target_link_libraries(LuaViewportTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(LuaViewportTest)
