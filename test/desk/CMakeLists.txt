add_executable(DeskLibTest
  DeskLibTest.cpp
  ClockFacesTest.cpp
  OpenMeteoTest.cpp
  AgentStatsTest.cpp
  PomodoroTest.cpp
  NetHandoverTest.cpp
  RemindersTest.cpp
  IcsTest.cpp
  AgendaTest.cpp
  ${REPO_ROOT}/lib/Desk/AgentStats.cpp
  ${REPO_ROOT}/lib/Desk/Pomodoro.cpp
  ${REPO_ROOT}/lib/Desk/Reminders.cpp
  ${REPO_ROOT}/lib/Desk/Lunar.cpp
  ${REPO_ROOT}/lib/Desk/Ics.cpp
  ${REPO_ROOT}/lib/Desk/Agenda.cpp
  ${REPO_ROOT}/lib/Desk/DeskWeather.cpp
  ${REPO_ROOT}/lib/Desk/OpenMeteo.cpp
)

target_include_directories(DeskLibTest PRIVATE
  ${REPO_ROOT}/lib/Desk
)

target_link_libraries(DeskLibTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
  ArduinoJson
)

target_compile_definitions(DeskLibTest PRIVATE DESK_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")

gtest_discover_tests(DeskLibTest)
