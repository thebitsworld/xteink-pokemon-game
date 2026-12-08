#pragma once

#if CROSSINK_DESK && CROSSINK_REMINDERS

#include <FreeInkApp.h>
#include <FreeInkUIGfxRenderer.h>
#include <Reminders.h>

#include <array>
#include <atomic>
#include <string>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// Settings > System > Desk > Reminders and alarms (PLAN 40): the list from /.crosspoint/reminders.txt and an editor
// for one reminder - time (the 12-hour picker the frontlight schedule uses), repeat (once on a day, every day,
// weekdays, weekends or chosen days), alarm or reminder, label (keyboard), on/off, save, delete.
class RemindersActivity final : public Activity {
  using UiApp = freeink::ui::FreeInkApp<24, 4>;
  static constexpr size_t kMaxRows = 20;

 public:
  RemindersActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Row : uint8_t { Time, Repeat, Day, Weekday, Kind, Label, Active, Save, Delete };
  struct EditRow {
    Row kind;
    int8_t weekday;  // Row::Weekday: 0 Monday ... 6 Sunday
  };

  bool editing = false;
  int editIndex = -1;  // -1: a new reminder
  desk::Reminder draft;
  std::array<EditRow, kMaxRows> editRows{};
  int editRowCount = 0;
  bool customDays = false;  // the repeat row shows "Chosen days"

  int selected = 0;
  int topIndex = 0;
  int visibleRows = 1;
  ButtonNavigator buttonNavigator;
  freeink::ui::GfxRendererTarget uiTarget;
  UiApp app;
  std::atomic<bool> uiReady{false};
  std::array<freeink::ui::ListItem, kMaxRows> items{};
  std::array<std::string, kMaxRows> labels;
  std::array<std::string, kMaxRows> values;

  int rowCount() const;
  void buildEditRows();
  void openEditor(int index);
  void activate(int row);
  void activateListRow(int row);
  void activateEditRow(int row);
  std::string repeatText(const desk::Reminder& r) const;
  static std::string dayText(int32_t date);
  static int32_t today();

  static void screenBuilder(UiApp::ScreenType& screen, void* user);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  void buildScreen(UiApp::ScreenType& screen);
};

#endif  // CROSSINK_DESK && CROSSINK_REMINDERS
