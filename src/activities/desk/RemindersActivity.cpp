#include "RemindersActivity.h"

#if CROSSINK_DESK && CROSSINK_REMINDERS

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "ReminderService.h"
#include "activities/settings/FrontlightTimePickerActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
constexpr fui::ActionId ACTION_ROW = 1;
constexpr int kDayChoices = 31;  // a one-off: today and the next 30 days

// Short weekday names (Monday first) from Desk's strings (which count from Sunday).
const char* weekdayShort(const int mon0) {
  switch ((mon0 + 1) % 7) {
    case 0: return tr(STR_DESK_WEEKDAY_SHORT_0);
    case 1: return tr(STR_DESK_WEEKDAY_SHORT_1);
    case 2: return tr(STR_DESK_WEEKDAY_SHORT_2);
    case 3: return tr(STR_DESK_WEEKDAY_SHORT_3);
    case 4: return tr(STR_DESK_WEEKDAY_SHORT_4);
    case 5: return tr(STR_DESK_WEEKDAY_SHORT_5);
    default: return tr(STR_DESK_WEEKDAY_SHORT_6);
  }
}
const char* weekdayLong(const int mon0) {
  switch ((mon0 + 1) % 7) {
    case 0: return tr(STR_DESK_WEEKDAY_0);
    case 1: return tr(STR_DESK_WEEKDAY_1);
    case 2: return tr(STR_DESK_WEEKDAY_2);
    case 3: return tr(STR_DESK_WEEKDAY_3);
    case 4: return tr(STR_DESK_WEEKDAY_4);
    case 5: return tr(STR_DESK_WEEKDAY_5);
    default: return tr(STR_DESK_WEEKDAY_6);
  }
}
}  // namespace

RemindersActivity::RemindersActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Reminders", renderer, mappedInput), uiTarget(makeUiTarget(renderer)), app(uiTarget, uiTarget.deviceContext()) {}

int32_t RemindersActivity::today() {
  int64_t now = 0;
  if (!reminders::nowLocalMinute(&now)) return 0;
  return static_cast<int32_t>(now / 1440);
}

std::string RemindersActivity::dayText(const int32_t date) {
  const int32_t t = today();
  if (date == t) return tr(STR_DESK_TODAY);
  if (date == t + 1) return tr(STR_DESK_TOMORROW);
  int y = 0, m = 0, d = 0;
  desk::civilFromDays(date, y, m, d);
  char buf[40];
  snprintf(buf, sizeof(buf), "%s %d/%d", weekdayShort(desk::weekdayMon0(date)), d, m);
  return buf;
}

std::string RemindersActivity::repeatText(const desk::Reminder& r) const {
  if (r.days == 0) return dayText(r.date);
  if (r.days == desk::kDaysAll) return tr(STR_REMINDER_DAILY);
  if (r.days == desk::kDaysWeekdays) return tr(STR_REMINDER_WEEKDAYS);
  if (r.days == desk::kDaysWeekends) return tr(STR_REMINDER_WEEKENDS);
  std::string out;
  for (int d = 0; d < 7; ++d) {
    if (!(r.days & (1u << d))) continue;
    if (!out.empty()) out += ' ';
    out += weekdayShort(d);
  }
  return out;
}

void RemindersActivity::onEnter() {
  Activity::onEnter();
  reminders::reload();
  editing = false;
  selected = 0;
  topIndex = 0;
  applySharedUiTheme(app, uiTarget);
  app.on(ACTION_ROW, &RemindersActivity::onRowEvent, this);
  app.setScreen(&RemindersActivity::screenBuilder, this);
  requestUpdate();
}

int RemindersActivity::rowCount() const {
  return editing ? editRowCount : static_cast<int>(reminders::list().size()) + 1;  // + "Add a reminder"
}

void RemindersActivity::buildEditRows() {
  editRowCount = 0;
  const auto add = [this](const Row kind, const int weekday = -1) {
    if (editRowCount < static_cast<int>(kMaxRows)) editRows[editRowCount++] = EditRow{kind, static_cast<int8_t>(weekday)};
  };
  add(Row::Time);
  add(Row::Repeat);
  if (draft.days == 0) {
    add(Row::Day);
  } else {
    for (int d = 0; d < 7; ++d) add(Row::Weekday, d);
  }
  add(Row::Kind);
  add(Row::Label);
  add(Row::Active);
  add(Row::Save);
  if (editIndex >= 0) add(Row::Delete);
}

void RemindersActivity::openEditor(const int index) {
  const auto& l = reminders::list();
  editIndex = index >= 0 && index < static_cast<int>(l.size()) ? index : -1;
  if (editIndex >= 0) {
    draft = l[editIndex];
  } else {
    // A new one: the next whole hour, once.
    draft = desk::Reminder{};
    int64_t now = 0;
    if (reminders::nowLocalMinute(&now)) {
      const int64_t at = (now / 60 + 1) * 60;
      draft.date = static_cast<int32_t>(at / 1440);
      draft.hour = static_cast<uint8_t>((at % 1440) / 60);
    }
  }
  customDays = draft.days != 0 && draft.days != desk::kDaysAll && draft.days != desk::kDaysWeekdays &&
               draft.days != desk::kDaysWeekends;
  editing = true;
  selected = 0;
  topIndex = 0;
  buildEditRows();
  requestUpdate();
}

void RemindersActivity::activate(const int row) {
  if (editing) {
    activateEditRow(row);
  } else {
    activateListRow(row);
  }
}

void RemindersActivity::activateListRow(const int row) {
  const int count = static_cast<int>(reminders::list().size());
  if (row == count) {
    if (count >= static_cast<int>(desk::kMaxReminders)) return;
    openEditor(-1);
  } else if (row >= 0 && row < count) {
    openEditor(row);
  }
}

void RemindersActivity::activateEditRow(const int row) {
  if (row < 0 || row >= editRowCount) return;
  const EditRow& er = editRows[row];
  switch (er.kind) {
    case Row::Time:
      startActivityForResult(
          std::make_unique<FrontlightTimePickerActivity>(renderer, mappedInput, StrId::STR_REMINDER_TIME,
                                                         static_cast<uint16_t>(draft.hour * 60 + draft.minute)),
          [this](const ActivityResult& result) {
            if (!result.isCancelled) {
              const uint32_t v = std::get<IntervalResult>(result.data).value % 1440;
              draft.hour = static_cast<uint8_t>(v / 60);
              draft.minute = static_cast<uint8_t>(v % 60);
            }
            requestUpdate();
          });
      return;
    case Row::Repeat: {
      // Once -> every day -> weekdays -> weekends -> (chosen days, when it had them) -> once.
      const uint8_t d = draft.days;
      if (d == 0) {
        draft.days = desk::kDaysAll;
      } else if (d == desk::kDaysAll && !customDays) {
        draft.days = desk::kDaysWeekdays;
      } else if (d == desk::kDaysWeekdays && !customDays) {
        draft.days = desk::kDaysWeekends;
      } else {
        draft.days = 0;
        customDays = false;
        if (draft.date < today()) draft.date = today();
      }
      if (draft.days == 0 && draft.date == 0) draft.date = today();
      buildEditRows();
      break;
    }
    case Row::Day: {
      const int32_t t = today();
      draft.date = draft.date < t || draft.date >= t + kDayChoices - 1 ? t : draft.date + 1;
      break;
    }
    case Row::Weekday: {
      const uint8_t bit = static_cast<uint8_t>(1u << er.weekday);
      const uint8_t next = draft.days ^ bit;
      if (next != 0) draft.days = next;  // the last day stays: "Once" is on the repeat row
      customDays = true;
      break;
    }
    case Row::Kind:
      draft.alarm = !draft.alarm;
      break;
    case Row::Label:
      startActivityForResult(std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_REMINDER_LABEL),
                                                                     draft.label, desk::kMaxReminderLabel),
                             [this](const ActivityResult& result) {
                               if (!result.isCancelled) {
                                 if (const auto* k = std::get_if<KeyboardResult>(&result.data)) draft.label = k->text;
                               }
                               requestUpdate();
                             });
      return;
    case Row::Active:
      draft.enabled = !draft.enabled;
      break;
    case Row::Save: {
      auto& l = reminders::list();
      if (editIndex >= 0 && editIndex < static_cast<int>(l.size())) {
        l[editIndex] = draft;
      } else if (l.size() < desk::kMaxReminders) {
        l.push_back(draft);
      }
      reminders::save();
      editing = false;
      selected = editIndex >= 0 ? editIndex : static_cast<int>(l.size()) - 1;
      topIndex = 0;
      break;
    }
    case Row::Delete: {
      auto& l = reminders::list();
      if (editIndex >= 0 && editIndex < static_cast<int>(l.size())) {
        l.erase(l.begin() + editIndex);
        reminders::save();
      }
      editing = false;
      selected = 0;
      topIndex = 0;
      break;
    }
  }
  requestUpdate();
}

void RemindersActivity::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<RemindersActivity*>(user);
  if (event.value < 0 || event.value >= self->rowCount()) return;
  self->selected = event.value;
  self->app.clearTapFlash();
  self->activate(event.value);
}

void RemindersActivity::loop() {
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput, safe);
  if (TouchHeaderBackButton::wasTapped(mappedInput, header) ||
      mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (editing) {
      // Back from the editor drops the changes.
      editing = false;
      selected = std::max(0, editIndex);
      topIndex = 0;
      requestUpdate();
      return;
    }
    finish();
    return;
  }
  if (uiReady) {
    const fui::InputSnapshot snap = touchSnapshotFrom(mappedInput);
    if (snap.touchPressed || snap.touchReleased) {
      const auto event = app.route(snap);
      if (app.invalidated()) requestUpdate();
      if (event) return;
    }
  }
  const int total = rowCount();
  const auto moveSelection = [this, total](const int index) {
    selected = index;
    topIndex = followListSelection(selected, topIndex, visibleRows, total);
    requestUpdate();
  };
  buttonNavigator.onNextRelease([&] { moveSelection(ButtonNavigator::nextIndex(selected, total)); });
  buttonNavigator.onPreviousRelease([&] { moveSelection(ButtonNavigator::previousIndex(selected, total)); });
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) activate(selected);
}

void RemindersActivity::screenBuilder(UiApp::ScreenType& screen, void* user) {
  static_cast<RemindersActivity*>(user)->buildScreen(screen);
}

void RemindersActivity::buildScreen(UiApp::ScreenType& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  setUiContentMargin(screen, renderer,
                     fui::Insets{static_cast<int16_t>(TouchHeaderBackButton::contentTop(renderer, mappedInput, safe.y)),
                                 static_cast<int16_t>(renderer.getScreenWidth() - safe.x - safe.width),
                                 static_cast<int16_t>(renderer.getScreenHeight() - safe.y - safe.height),
                                 static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  // A note above the list: no clock set, or no reminders yet (where else they come from).
  const auto& l = reminders::list();
  int64_t now = 0;
  const char* note = !reminders::nowLocalMinute(&now) ? tr(STR_REMINDER_NO_CLOCK)
                     : !editing && l.empty()           ? tr(STR_REMINDER_NONE)
                                                       : nullptr;
  if (note) {
    const int lines = static_cast<int>(
        renderer.wrappedText(UI_10_FONT_ID, note, safe.width - 2 * metrics.contentSidePadding, 4).size());
    fui::TextAreaProps text;
    text.text = note;
    text.showCaret = false;
    screen.textArea(text, static_cast<int16_t>(std::max(1, lines) * renderer.getLineHeight(UI_10_FONT_ID) + 8));
    screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  }
  fui::ListProps props;
  props.labelText = screen.theme().bodyText;
  const auto rows = configureUiList(props, screen.theme(), screen.body());
  visibleRows = std::min<int>(rows > 0 ? rows : 1, static_cast<int>(kMaxRows));
  const int total = rowCount();
  topIndex = followListSelection(selected, topIndex, visibleRows, total);
  const int drawCount = std::min(visibleRows, total - topIndex);
  for (int i = 0; i < drawCount; ++i) {
    const int row = topIndex + i;
    fui::ListItem& it = items[i];
    it = fui::ListItem{};
    labels[i].clear();
    values[i].clear();
    if (!editing) {
      if (row < static_cast<int>(l.size())) {
        const desk::Reminder& r = l[row];
        labels[i] = desk::clockText(r) + "  " +
                    (r.label.empty() ? std::string(r.alarm ? tr(STR_ALARM) : tr(STR_REMINDER)) : r.label);
        values[i] = r.enabled ? repeatText(r) : std::string(tr(STR_STATE_OFF));
      } else {
        labels[i] = std::string("+ ") + tr(STR_REMINDER_ADD);
      }
    } else {
      const EditRow& er = editRows[row];
      switch (er.kind) {
        case Row::Time:
          labels[i] = tr(STR_REMINDER_TIME);
          values[i] = desk::clockText(draft);
          break;
        case Row::Repeat:
          labels[i] = tr(STR_REMINDER_REPEAT);
          values[i] = draft.days == 0                     ? tr(STR_REMINDER_ONCE)
                      : customDays                        ? tr(STR_REMINDER_CHOSEN_DAYS)
                      : draft.days == desk::kDaysAll      ? tr(STR_REMINDER_DAILY)
                      : draft.days == desk::kDaysWeekdays ? tr(STR_REMINDER_WEEKDAYS)
                      : draft.days == desk::kDaysWeekends ? tr(STR_REMINDER_WEEKENDS)
                                                          : tr(STR_REMINDER_CHOSEN_DAYS);
          break;
        case Row::Day:
          labels[i] = tr(STR_REMINDER_DAY);
          values[i] = dayText(draft.date);
          break;
        case Row::Weekday:
          labels[i] = weekdayLong(er.weekday);
          it.toggle = true;
          it.toggleChecked = (draft.days & (1u << er.weekday)) != 0;
          break;
        case Row::Kind:
          labels[i] = tr(STR_REMINDER_KIND);
          values[i] = draft.alarm ? tr(STR_ALARM) : tr(STR_REMINDER);
          break;
        case Row::Label:
          labels[i] = tr(STR_REMINDER_LABEL);
          values[i] = draft.label;
          break;
        case Row::Active:
          labels[i] = tr(STR_REMINDER_ACTIVE);
          it.toggle = true;
          it.toggleChecked = draft.enabled;
          break;
        case Row::Save:
          labels[i] = tr(STR_SAVE);
          it.bold = true;
          break;
        case Row::Delete:
          labels[i] = tr(STR_DELETE);
          break;
      }
    }
    it.label = labels[i].c_str();
    it.value = values[i].empty() ? nullptr : values[i].c_str();
    it.actionValue = static_cast<int16_t>(row);
  }
  props.items = items.data();
  props.count = static_cast<uint16_t>(std::max(0, drawCount));
  props.selectedIndex = selected - topIndex;
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  props.topIndex = 0;
  screen.list(props);
  fui::drawListScrollIndicator(screen.target(), screen.body(), static_cast<size_t>(total), visibleRows, topIndex,
                               screen.theme().listScrollWidth, screen.theme().listScrollSide,
                               screen.theme().listScrollInset);
}

void RemindersActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput, safe);
  const char* title = editing ? (editIndex >= 0 ? tr(STR_REMINDER_EDIT) : tr(STR_REMINDER_ADD)) : tr(STR_REMINDERS);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, uiTarget, header, title, false);
  } else {
    GUI.drawHeader(renderer, header, title);
  }
  uiReady = false;
  renderUiApp(app, uiTarget);
  uiReady = true;
  const auto labelsHint =
      mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labelsHint.btn1, labelsHint.btn2, labelsHint.btn3, labelsHint.btn4, true);
  renderer.displayBuffer();
}

#endif  // CROSSINK_DESK && CROSSINK_REMINDERS
