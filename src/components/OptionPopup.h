#pragma once
#include <HalGPIO.h>
#include <I18n.h>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "GfxRenderer.h"
#include "MappedInputManager.h"
#include "components/OptionLabels.h"
#include "components/TouchActionButtons.h"
#include "components/UIScale.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/ButtonNavigator.h"
#if CROSSINK_INK_UI
#include <InkUi.h>

#include "components/InkTheme.h"
#endif

#if FREEINK_DEVICE_PICCO && CROSSINK_BATTERY_DIAG_LOG
#include "util/BatteryDiagnosticLog.h"
#endif

class OptionPopup {
 public:
#ifdef SIMULATOR
  int simulatorSelectedIndex() const { return selectedIndex; }
  Rect simulatorOptionRect(const int index) const {
    const int visibleIndex = index - layout.firstOptionIndex;
    if (visibleIndex < 0 || visibleIndex >= static_cast<int>(layout.options.size())) return Rect{};
    return layout.options[visibleIndex];
  }
  bool simulatorOptionDisabled(const int index) const { return isDisabled(index); }
  const char* simulatorOptionLabel(const int index) const { return labels()[index]; }
#endif

  struct Note {
    constexpr Note(const char* label = nullptr, const char* body = nullptr, const char* secondLabel = nullptr,
                   const char* secondBody = nullptr)
        : boldLabel(label), body(body), secondBoldLabel(secondLabel), secondBody(secondBody) {}

    const char* boldLabel;
    const char* body;
    const char* secondBoldLabel;
    const char* secondBody;

    bool visible() const { return boldLabel && body; }
  };

  void show(StrId titleId, const StrId* optionIds, int optionCount, int currentIndex, std::function<void(int)> onSelect,
            Note note = Note()) {
    title = I18N.get(titleId);
    ownedStrings.resize(optionCount);
    for (int i = 0; i < optionCount; i++) {
      ownedStrings[i] = I18N.get(optionIds[i]);
    }
    onSelectCallback = std::move(onSelect);
    popupNote = note;
    prepareStandardShow();
    activate(currentIndex);
  }

  void show(const char* titleStr, const char* const* options, int optionCount, int currentIndex,
            std::function<void(int)> onSelect, Note note = Note()) {
    title = titleStr;
    ownedStrings.resize(optionCount);
    for (int i = 0; i < optionCount; i++) {
      ownedStrings[i] = options[i];
    }
    onSelectCallback = std::move(onSelect);
    popupNote = note;
    prepareStandardShow();
    activate(currentIndex);
  }

  void show(StrId titleId, const std::vector<std::string>& options, int currentIndex, std::function<void(int)> onSelect,
            Note note = Note()) {
    title = I18N.get(titleId);
    ownedStrings = options;
    onSelectCallback = std::move(onSelect);
    popupNote = note;
    prepareStandardShow();
    activate(currentIndex);
  }

  void showConfirmed(StrId titleId, const std::vector<std::string>& options, int currentIndex,
                     std::function<void(int)> onActivate, std::function<void()> onSave,
                     std::function<void()> onCancel) {
    borrowedLabels = {};
    title = I18N.get(titleId);
    ownedStrings = options;
    onSelectCallback = std::move(onActivate);
    onSaveCallback = std::move(onSave);
    onCancelCallback = std::move(onCancel);
    primaryOptionIndex = -1;
    popupNote = Note();
    confirmationMode = true;
    dividerAfterOption = -1;
    selectionArrow = false;
    activate(currentIndex);
  }

  void showBorrowed(StrId titleId, OptionLabels labels, int currentIndex, std::function<void(int)> onSelect,
                    Note note = Note()) {
    clear();
    title = I18N.get(titleId);
    onSelectCallback = std::move(onSelect);
    popupNote = note;
    prepareStandardShow();
    borrowedLabels = labels;
    activate(currentIndex);
  }

  // Notes borrow their text, which must outlive the popup. Allocate the small
  // per-option list once when opening, then reuse it while moving the highlight.
  void setOptionNotes(std::vector<Note> notes) {
    optionNotes = std::move(notes);
    layoutValid = false;
  }

  void setCancelCallback(std::function<void()> onCancel) { onCancelCallback = std::move(onCancel); }

  // Disabled rows stay visible for context but cannot receive touch or button
  // selection. The caller supplies one flag per option after show().
  void setDisabledOptions(std::vector<bool> disabled) {
    disabledOptions = std::move(disabled);
    if (disabledOptions.size() != ownedStrings.size()) disabledOptions.assign(ownedStrings.size(), false);
    selectedIndex = firstEnabledIndex(selectedIndex, 1);
    firstOptionIndex = -1;
    layoutValid = false;
  }

  // Confirmation-style option lists can mark one option as the primary action
  // without changing the appearance of ordinary option selectors.
  void setPrimaryOptionIndex(const int index) {
    primaryOptionIndex = index;
    layoutValid = false;
  }

  void setDividerAfterOption(const int index) { dividerAfterOption = index; }
  void setSelectionArrow(const bool enabled) { selectionArrow = enabled; }

  // Informational rows keep their normal appearance without dismissing the popup.
  void setInertOptionIndex(const int index) { inertOptionIndex = index; }

  void show(const char* titleStr, const std::vector<std::string>& options, int currentIndex,
            std::function<void(int)> onSelect, Note note = Note()) {
    title = titleStr;
    ownedStrings = options;
    onSelectCallback = std::move(onSelect);
    popupNote = note;
    prepareStandardShow();
    activate(currentIndex);
  }

  // Dismiss on the press edge and suppress its matching release, so an
  // activity revealed beneath a popup cannot receive the same tap.
  void setDismissOnOutsideTouchDown(bool enabled) { dismissOnOutsideTouchDown = enabled; }

  // Actions that repaint synchronously can suppress the redundant update queued
  // after their selection callback returns.
  void skipPostSelectionUpdate() { skipPostSelectionUpdate_ = true; }

  // Retire a completed popup before starting memory-intensive work. Call only
  // after its selection callback returns, while holding the render lock.
  void clear() {
    active = false;
    borrowedLabels = {};
    std::vector<std::string>().swap(ownedStrings);
    std::vector<bool>().swap(disabledOptions);
    std::vector<Note>().swap(optionNotes);
    onSelectCallback = nullptr;
    onSaveCallback = nullptr;
    onCancelCallback = nullptr;
    popupNote = Note();
    layout = Layout{};
    layoutValid = false;
  }

  bool handleInput(MappedInputManager& input, const std::function<void()>& requestUpdate) {
    if (!active) return false;

    const int count = static_cast<int>(labels().size());
    if (count <= 0) {
      active = false;
      return true;
    }
    int tx = 0;
    int ty = 0;
    if (input.wasScreenTouchDown(tx, ty)) {
      touchDownOptionIndex = -1;
      touchDownTarget = TouchTarget::None;
      const auto& hitLayout = getLayout(input.getRenderer());
      for (int i = 0; i < static_cast<int>(hitLayout.options.size()); i++) {
        if (contains(hitLayout.options[i], tx, ty)) {
          const int optionIndex = hitLayout.firstOptionIndex + i;
          if (isDisabled(optionIndex) || optionIndex == inertOptionIndex) break;
          touchDownOptionIndex = optionIndex;
          touchDownTarget = TouchTarget::Option;
          break;
        }
      }
      if (confirmationMode && contains(hitLayout.cancel, tx, ty)) {
        touchDownTarget = TouchTarget::Cancel;
        return true;
      }
      if (confirmationMode && contains(hitLayout.save, tx, ty)) {
        touchDownTarget = TouchTarget::Save;
        return true;
      }
      if (dismissOnOutsideTouchDown && !contains(hitLayout.dialog, tx, ty)) {
        input.suppressCurrentTouchContact();
        cancel(input, requestUpdate, false);
        return true;
      }
      if (confirmationMode && !contains(hitLayout.dialog, tx, ty)) {
        touchDownTarget = TouchTarget::Outside;
      }
      return true;
    }

    if (input.wasScreenTapped(tx, ty)) {
      const auto& hitLayout = getLayout(input.getRenderer());
      if (touchDownTarget == TouchTarget::Cancel && contains(hitLayout.cancel, tx, ty)) {
        cancel(input, requestUpdate, false);
        return true;
      }
      if (touchDownTarget == TouchTarget::Save && contains(hitLayout.save, tx, ty)) {
        confirm(input, requestUpdate, false);
        return true;
      }
      if (touchDownTarget == TouchTarget::Outside && !contains(hitLayout.dialog, tx, ty)) {
        cancel(input, requestUpdate, false);
        return true;
      }
      if (touchDownTarget == TouchTarget::Option && touchDownOptionIndex >= 0) {
        selectedIndex = touchDownOptionIndex;
        touchDownOptionIndex = -1;
        selectTouchOption(input, requestUpdate);
        return true;
      }
      for (int i = 0; i < static_cast<int>(hitLayout.options.size()); i++) {
        if (contains(hitLayout.options[i], tx, ty)) {
          const int optionIndex = hitLayout.firstOptionIndex + i;
          if (!isDisabled(optionIndex) && optionIndex != inertOptionIndex) {
            selectedIndex = optionIndex;
            selectTouchOption(input, requestUpdate);
          }
          return true;
        }
      }
      // Taps on the dialog chrome (title, padding) keep the popup open; taps outside dismiss it
      if (contains(hitLayout.dialog, tx, ty)) return true;
      cancel(input, requestUpdate, false);
      return true;
    }

    const auto swipe = input.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
      const auto& hitLayout = getLayout(input.getRenderer());
      const int visibleCount = static_cast<int>(hitLayout.options.size());
      if (visibleCount < count) {
        const int delta = swipe == MappedInputManager::SwipeDir::Up ? visibleCount : -visibleCount;
        const int next = std::clamp(hitLayout.firstOptionIndex + delta, 0, count - visibleCount);
        if (next != firstOptionIndex) {
          firstOptionIndex = next;
          layoutValid = false;
          requestUpdate();
        }
      }
      touchDownOptionIndex = -1;
      touchDownTarget = TouchTarget::None;
      return true;
    }

    const auto& buttonLayout = getLayout(input.getRenderer());
    const int visibleCount = static_cast<int>(buttonLayout.options.size());
    const auto movePrevious = [&](const bool page) {
      if (confirmationMode && footerFocused) {
        footerFocused = false;
        selectedIndex = count - 1;
      } else if (confirmationMode && selectedIndex == 0) {
        footerFocused = true;
      } else {
        const int next = page ? ButtonNavigator::previousPageIndex(selectedIndex, count, visibleCount)
                              : ButtonNavigator::previousIndex(selectedIndex, count);
        selectedIndex = firstEnabledIndex(next, -1);
      }
      followSelection(visibleCount, count);
      layoutValid = false;
      requestUpdate();
    };
    const auto moveNext = [&](const bool page) {
      if (confirmationMode && footerFocused) {
        footerFocused = false;
        selectedIndex = 0;
      } else if (confirmationMode && selectedIndex == count - 1) {
        footerFocused = true;
      } else {
        const int next = page ? ButtonNavigator::nextPageIndex(selectedIndex, count, visibleCount)
                              : ButtonNavigator::nextIndex(selectedIndex, count);
        selectedIndex = firstEnabledIndex(next, 1);
      }
      followSelection(visibleCount, count);
      layoutValid = false;
      requestUpdate();
    };
    buttonNavigator.onPreviousRelease([&movePrevious] { movePrevious(false); });
    buttonNavigator.onNextRelease([&moveNext] { moveNext(false); });
    buttonNavigator.onPreviousContinuous([&movePrevious] { movePrevious(true); });
    buttonNavigator.onNextContinuous([&moveNext] { moveNext(true); });

    if (input.wasPressed(MappedInputManager::Button::Confirm)) {
      if (confirmationMode && !footerFocused) {
        activateSelection(input, requestUpdate, true);
      } else if (confirmationMode) {
        confirm(input, requestUpdate, true);
      } else {
        save(input, requestUpdate, true);
      }
      return true;
    } else if (input.wasReleased(MappedInputManager::Button::Back)) {
      // Consume the release that closes the popup so a reader does not also
      // treat it as its Back-to-Home action on the following frame.
      cancel(input, requestUpdate, false);
      return true;
    }
    return true;
  }

  bool processRender(GfxRenderer& renderer, const MappedInputManager& input) const {
    if (!active) return false;
#if CROSSINK_INK_UI
    // New UI: a sheet over the screen; button devices keep the key hints under it.
    if (!inkTheme(renderer).touch) {
      const char* hints[4] = {confirmationMode ? tr(STR_CANCEL) : tr(STR_BACK),
                              confirmationMode && footerFocused ? tr(STR_SAVE) : tr(STR_SELECT), tr(STR_DIR_UP),
                              tr(STR_DIR_DOWN)};
      renderer.fillRect(0, renderer.getScreenHeight() - inkTheme(renderer).hintBarH, renderer.getScreenWidth(),
                        inkTheme(renderer).hintBarH, false);
      ink::keyHints(renderer, inkTheme(renderer), hints);
    }
    render(renderer);
    renderer.displayBuffer();
    return true;
#endif
    const auto popupLabels = input.mapLabels(
        confirmationMode ? MappedInputManager::Label(tr(STR_CANCEL)) : input.withBackArrow(tr(STR_BACK)),
        confirmationMode && footerFocused ? tr(STR_SAVE) : tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
    GUI.drawButtonHints(renderer, popupLabels.btn1, popupLabels.btn2, popupLabels.btn3, popupLabels.btn4, true);
    render(renderer);
#if FREEINK_DEVICE_PICCO && CROSSINK_BATTERY_DIAG_LOG
    // The in-place popup and bottom hints leave the strip above the dialog on screen.
    BatteryDiagnosticLog::retainDisplayAbove(getLayout(renderer).dialog.y -
                                             UITheme::getInstance().getMetrics().popupFrameThickness);
#endif
    renderer.displayBuffer();
    return true;
  }

  void render(const GfxRenderer& renderer) const {
    if (!active) return;
#if CROSSINK_INK_UI
    renderInk(renderer);
    return;
#endif
    const auto& renderLayout = getLayout(renderer);
    const auto& note = selectedNote();
    GUI.drawOptionPopup(renderer, title.c_str(), labels(), selectedIndex, confirmationMode, tr(STR_CANCEL),
                        tr(STR_SAVE), footerFocused, primaryOptionIndex, note.boldLabel, note.body,
                        renderLayout.firstOptionIndex, note.secondBoldLabel, note.secondBody);
    const int visibleIndex = dividerAfterOption - renderLayout.firstOptionIndex;
    if (visibleIndex >= 0 && visibleIndex + 1 < static_cast<int>(renderLayout.options.size())) {
      const auto& row = renderLayout.options[visibleIndex];
      const auto& next = renderLayout.options[visibleIndex + 1];
      const int y = (row.y + row.height + next.y) / 2;
      const int inset = UITheme::getInstance().getMetrics().optionPopupInnerPadding;
      renderer.drawLine(renderLayout.dialog.x + inset, y, renderLayout.dialog.x + renderLayout.dialog.width - inset, y);
    }
    const int selectedVisibleIndex = selectedIndex - renderLayout.firstOptionIndex;
    if (selectionArrow && selectedVisibleIndex >= 0 &&
        selectedVisibleIndex < static_cast<int>(renderLayout.options.size())) {
      const auto& row = renderLayout.options[selectedVisibleIndex];
      const int x = row.x + 8;
      const int y = row.y + row.height / 2;
      const int xs[] = {x, x, x + 9};
      const int ys[] = {y - 6, y + 6, y};
      renderer.fillPolygon(xs, ys, 3, UITheme::getInstance().getMetrics().optionPopupSelectionLight);
    }
  }

  bool isActive() const { return active; }

  void dismiss(MappedInputManager& input, const std::function<void()>& requestUpdate) {
    if (active) cancel(input, requestUpdate, false);
  }

 private:
  struct Layout {
    Rect dialog{0, 0, 0, 0};
    std::vector<Rect> options;
    Rect cancel{0, 0, 0, 0};
    Rect save{0, 0, 0, 0};
    TouchActionButtons::Layout footer;
    int firstOptionIndex = 0;
  };

  enum class TouchTarget : uint8_t { None, Option, Cancel, Save, Outside };

  // Text measurement is expensive and wasScreenTouchDown() is level-triggered, so the
  // layout is computed once per show() and cached rather than rebuilt every loop().
  const Layout& getLayout(const GfxRenderer& renderer) const {
    if (layoutValid) return layout;
#if CROSSINK_INK_UI
    return inkLayout(renderer);
#endif

    const auto& metrics = UITheme::getInstance().getMetrics();
    const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
    const int pageWidth = safe.width;
    const int pageHeight = safe.height;
    const int optionFontId = uiScaleSpec().bodyFontId;
    const bool touch = gpio.hasTouch();
    const EpdFontFamily::Style optionStyle =
        metrics.optionPopupOptionFontBold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;

    const bool touchActionStyle = touch && primaryOptionIndex >= 0 && labels().size() == 2;
    const int itemSpacing = touchActionStyle ? TouchActionButtons::kDefaultGap : metrics.optionPopupItemSpacing;
    const int innerPadding = metrics.optionPopupInnerPadding;
    const int selectionHPadding = metrics.optionPopupSelectionHPadding;
    const int selectionVPadding = metrics.optionPopupSelectionVPadding;

    const int optionLineHeight = renderer.getLineHeight(optionFontId);
    const int titleLineHeight = renderer.getLineHeight(UI_12_FONT_ID);
    const int noteLineHeight = renderer.getLineHeight(UI_10_FONT_ID);
    const auto& note = selectedNote();
    const int noteHeight = note.visible() ? noteLineHeight * 2 + metrics.optionPopupTitleGap : 0;
    const int rowHeight =
        touchActionStyle ? TouchActionButtons::kDefaultHeight : optionLineHeight + selectionVPadding * 2;

    int maxTextWidth = renderer.getTextWidth(UI_12_FONT_ID, title.c_str(), EpdFontFamily::BOLD);
    const auto options = labels();
    for (size_t i = 0; i < options.size(); ++i) {
      const char* opt = options[i];
      const auto style = primaryOptionIndex == static_cast<int>(i) ? EpdFontFamily::BOLD : optionStyle;
      const int width = renderer.getTextWidth(optionFontId, opt, style);
      if (width > maxTextWidth) maxTextWidth = width;
    }
    const auto measureNote = [&](const Note& candidate) {
      if (!candidate.visible()) return;
      const auto measureLine = [&](const char* label, const char* body) {
        if (!label || !body) return;
        const int width = renderer.getTextWidth(UI_10_FONT_ID, label, EpdFontFamily::BOLD) +
                          renderer.getSpaceWidth(UI_10_FONT_ID) + renderer.getTextWidth(UI_10_FONT_ID, body);
        maxTextWidth = std::max(maxTextWidth, width);
      };
      measureLine(candidate.boldLabel, candidate.body);
      measureLine(candidate.secondBoldLabel, candidate.secondBody);
    };
    measureNote(note);

    const int optionCount = static_cast<int>(labels().size());
    constexpr int footerHeight = 56;
    const int footerSpace = confirmationMode ? footerHeight : 0;
    const int maxDialogH = std::max(
        rowHeight + titleLineHeight + metrics.optionPopupTitleGap + noteHeight + innerPadding * 2 + footerSpace,
        pageHeight - metrics.optionPopupDialogSideMargin * 2);
    const int dialogW = std::min((maxTextWidth + innerPadding * 2 + selectionHPadding * 2 + metrics.scrollBarWidth +
                                  metrics.scrollBarRightOffset + selectionHPadding) *
                                     12 / 10,
                                 pageWidth - metrics.optionPopupDialogSideMargin * 2);
    const int titleContentWidth = std::max(1, dialogW - innerPadding * 2);
    const int maxTitleLines = std::max(
        1, (maxDialogH - innerPadding * 2 - metrics.optionPopupTitleGap - noteHeight - rowHeight - footerSpace) /
               titleLineHeight);
    const auto titleLines =
        renderer.wrappedText(UI_12_FONT_ID, title.c_str(), titleContentWidth, maxTitleLines, EpdFontFamily::BOLD);
    const int titleHeight = static_cast<int>(titleLines.size()) * titleLineHeight;
    const int maxListHeight = std::max(rowHeight, maxDialogH - innerPadding * 2 - titleHeight -
                                                      metrics.optionPopupTitleGap - noteHeight - footerSpace);
    const int rowStep = rowHeight + itemSpacing;
    const int visibleCount = std::max(1, std::min(optionCount, (maxListHeight + itemSpacing) / rowStep));
    const int safeSelectedIndex = std::clamp(selectedIndex, 0, optionCount - 1);
    const int centeredStart = std::clamp(safeSelectedIndex - visibleCount / 2, 0, optionCount - visibleCount);
    const int visibleStart =
        firstOptionIndex < 0 ? centeredStart : std::clamp(firstOptionIndex, 0, optionCount - visibleCount);
    const int listHeight = rowHeight * visibleCount + itemSpacing * (visibleCount - 1);
    const bool hasHiddenOptions = visibleCount < optionCount;
    const int scrollBarGutter =
        hasHiddenOptions ? metrics.scrollBarWidth + metrics.scrollBarRightOffset + selectionHPadding : 0;
    const int contentHeight = titleHeight + metrics.optionPopupTitleGap + noteHeight + listHeight;
    const int dialogH = contentHeight + innerPadding * 2 + footerSpace;
    const int dialogX = safe.x + (pageWidth - dialogW) / 2;
    const int dialogY = safe.y + (pageHeight - dialogH) / 2;
    const int itemRectX = dialogX + innerPadding;
    const int itemRectW = std::max(1, dialogW - innerPadding * 2 - scrollBarGutter);
    const int firstItemY = dialogY + innerPadding + titleHeight + metrics.optionPopupTitleGap + noteHeight;

    layout.dialog = Rect{dialogX, dialogY, dialogW, dialogH};
    layout.firstOptionIndex = visibleStart;
    firstOptionIndex = visibleStart;
    layout.footer = TouchActionButtons::Layout();
    if (confirmationMode) {
      const int footerY = dialogY + dialogH - footerSpace;
      const bool showCancelButton = gpio.hasTouch();
      layout.cancel = showCancelButton ? Rect{dialogX, footerY, dialogW / 2, footerHeight} : Rect();
      layout.save = showCancelButton ? Rect{dialogX + dialogW / 2, footerY, dialogW - dialogW / 2, footerHeight}
                                     : Rect{dialogX, footerY, dialogW, footerHeight};
    } else {
      layout.cancel = Rect();
      layout.save = Rect();
    }
    layout.options.clear();
    layout.options.reserve(visibleCount);
    if (touchActionStyle && visibleCount == 2) {
      const auto actions =
          TouchActionButtons::vertical(Rect{itemRectX, firstItemY, itemRectW, listHeight}, 2, rowHeight, itemSpacing);
      const int primaryOffset = primaryOptionIndex - visibleStart;
      const int secondaryOffset = primaryOffset == 0 ? 1 : 0;
      layout.options.resize(2);
      layout.options[primaryOffset] = actions.buttons[0];
      layout.options[secondaryOffset] = actions.buttons[1];
    } else {
      for (int i = 0; i < visibleCount; i++) {
        layout.options.push_back(Rect{itemRectX, firstItemY + i * (rowHeight + itemSpacing), itemRectW, rowHeight});
      }
    }
    layoutValid = true;
    return layout;
  }


#if CROSSINK_INK_UI
  // New UI: a sheet along the bottom edge (above the key hints on button devices), full width, top corners rounded.
  const Layout& inkLayout(const GfxRenderer& renderer) const {
    const auto& t = inkTheme(renderer);
    const int sw = renderer.getScreenWidth();
    const int sh = renderer.getScreenHeight();
    const int bottom = t.touch ? sh : sh - t.hintBarH;
    const int contentW = sw - 2 * t.margin;
    const auto titleLines = renderer.wrappedText(t.cardTitle.id, title.c_str(), contentW, 2, t.cardTitle.style);
    const int titleH = static_cast<int>(titleLines.size()) * renderer.getLineHeight(t.cardTitle.id);
    const auto& note = selectedNote();
    const int noteLines = note.visible() ? (note.secondBoldLabel && note.secondBody ? 2 : 1) : 0;
    const int noteH = noteLines * renderer.getLineHeight(t.secondary.id) + (noteLines ? t.gap / 2 : 0);
    const int footerH = confirmationMode ? t.controlH + t.gap : 0;
    const int top = t.pad * 2 + titleH + t.gap / 2 + noteH;
    const int fixedH = top + footerH + t.pad;
    const int maxH = std::min(sh * 4 / 5, bottom - t.statusH);
    const int optionCount = static_cast<int>(labels().size());
    const int visibleCount = std::max(1, std::min(optionCount, (maxH - fixedH) / t.rowH));
    const int safeSelected = std::clamp(selectedIndex, 0, std::max(0, optionCount - 1));
    const int centred = std::clamp(safeSelected - visibleCount / 2, 0, std::max(0, optionCount - visibleCount));
    const int start =
        firstOptionIndex < 0 ? centred : std::clamp(firstOptionIndex, 0, std::max(0, optionCount - visibleCount));
    const int sheetH = fixedH + visibleCount * t.rowH;
    layout.dialog = Rect{0, bottom - sheetH, sw, sheetH};
    layout.firstOptionIndex = start;
    firstOptionIndex = start;
    layout.footer = TouchActionButtons::Layout();
    layout.options.clear();
    layout.options.reserve(visibleCount);
    for (int i = 0; i < visibleCount; ++i) {
      layout.options.push_back(Rect{t.margin, layout.dialog.y + top + i * t.rowH, contentW, t.rowH});
    }
    if (confirmationMode) {
      const int fy = layout.dialog.y + sheetH - t.pad - t.controlH;
      if (t.touch) {
        const int half = (contentW - t.gap) / 2;
        layout.cancel = Rect{t.margin, fy, half, t.controlH};
        layout.save = Rect{t.margin + half + t.gap, fy, contentW - half - t.gap, t.controlH};
      } else {
        layout.cancel = Rect();
        layout.save = Rect{t.margin, fy, contentW, t.controlH};
      }
    } else {
      layout.cancel = Rect();
      layout.save = Rect();
    }
    layoutValid = true;
    return layout;
  }

  void renderInk(const GfxRenderer& renderer) const {
    const auto& t = inkTheme(renderer);
    const auto& L = getLayout(renderer);
    const Rect& d = L.dialog;
    const int corner = t.radius * 2;
    renderer.fillRoundedRect(d.x, d.y, d.width, d.height, corner, true, true, false, false, Color::White);
    renderer.drawRoundedRect(d.x, d.y, d.width, d.height + corner, t.border, corner, true, true, false, false, true);
    if (t.touch) {  // grab handle
      const int hw = ink::mm(t, 8.0f), hh = std::max(3, t.border * 2);
      renderer.fillRoundedRect(d.x + (d.width - hw) / 2, d.y + t.pad / 2, hw, hh, hh / 2, Color::Black);
    }

    const int contentW = d.width - 2 * t.margin;
    int y = d.y + t.pad * 2;
    for (const auto& line : renderer.wrappedText(t.cardTitle.id, title.c_str(), contentW, 2, t.cardTitle.style)) {
      ink::text(renderer, t.cardTitle, t.margin, y, line.c_str());
      y += renderer.getLineHeight(t.cardTitle.id);
    }
    y += t.gap / 2;
    const auto& note = selectedNote();
    const auto drawNote = [&](const char* label, const char* body) {
      if (!label || !body) return;
      const ink::Font bold{t.secondary.id, EpdFontFamily::BOLD};
      const int lw = ink::textWidth(renderer, bold, label);
      ink::text(renderer, bold, t.margin, y, label);
      ink::textFit(renderer, t.secondary, t.margin + lw + renderer.getSpaceWidth(t.secondary.id), y, body,
                   contentW - lw - renderer.getSpaceWidth(t.secondary.id));
      y += renderer.getLineHeight(t.secondary.id);
    };
    if (note.visible()) {
      drawNote(note.boldLabel, note.body);
      drawNote(note.secondBoldLabel, note.secondBody);
    }

    const auto options = labels();
    const int count = static_cast<int>(options.size());
    const bool buttons = !t.touch;
    for (int i = 0; i < static_cast<int>(L.options.size()); ++i) {
      const int index = L.firstOptionIndex + i;
      if (index >= count) break;
      const Rect& row = L.options[i];
      const bool chosen = index == selectedIndex;
      const bool focused = buttons && chosen && !(confirmationMode && footerFocused);
      if (focused) renderer.fillRect(row.x - t.pad, row.y, row.width + 2 * t.pad, row.height, true);
      const ink::Font f{t.body.id, (index == primaryOptionIndex || focused) ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR};
      const int cy = row.y + row.height / 2;
      const int markW = t.controlH;
      ink::textFit(renderer, f, row.x, ink::textTopForCentre(renderer, f, cy), options[index],
                   row.width - markW - t.gap, !focused);
      if (options.isDisabled(index)) {
        renderer.fillRect(row.x, cy, std::min(row.width - markW - t.gap, ink::textWidth(renderer, f, options[index])),
                          t.hairline, !focused);
      } else if (primaryOptionIndex < 0) {
        ink::radio(renderer, t, row.x + row.width - markW / 2, cy, chosen, focused);
      }
      if (!focused && i + 1 < static_cast<int>(L.options.size())) {
        renderer.fillRect(row.x, row.y + row.height - t.hairline, row.width, t.hairline, true);
      }
      if (index == dividerAfterOption && !focused) {
        renderer.fillRect(row.x, row.y + row.height - t.border, row.width, t.border, true);
      }
    }
    if (static_cast<int>(L.options.size()) < count && !L.options.empty()) {
      const int trackTop = L.options.front().y;
      const int trackH = static_cast<int>(L.options.size()) * t.rowH;
      const int thumbH = std::max(t.pad * 2, trackH * static_cast<int>(L.options.size()) / count);
      const int range = std::max(1, count - static_cast<int>(L.options.size()));
      const int thumbY = trackTop + (trackH - thumbH) * L.firstOptionIndex / range;
      renderer.fillRect(d.width - t.margin / 2 - t.border, thumbY, t.border, thumbH, true);
    }

    if (confirmationMode) {
      if (L.cancel.width > 0) {
        renderer.drawRoundedRect(L.cancel.x, L.cancel.y, L.cancel.width, L.cancel.height, t.border, t.radius, true);
        ink::textCentred(renderer, t.secondary, L.cancel.x, L.cancel.width, L.cancel.y + L.cancel.height / 2,
                         tr(STR_CANCEL));
      }
      renderer.fillRoundedRect(L.save.x, L.save.y, L.save.width, L.save.height, t.radius, Color::Black);
      ink::textCentred(renderer, ink::Font{t.secondary.id, EpdFontFamily::BOLD}, L.save.x, L.save.width,
                       L.save.y + L.save.height / 2, tr(STR_SAVE), false);
      if (buttons && footerFocused) {
        const int o = t.focusGap + t.focus;
        renderer.drawRoundedRect(L.save.x - o, L.save.y - o, L.save.width + 2 * o, L.save.height + 2 * o, t.focus,
                                 t.radius + o, true);
      }
    }
  }
#endif

  static bool contains(const Rect& rect, const int x, const int y) {
    return x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height;
  }

  bool active = false;
  bool dismissOnOutsideTouchDown = false;
  bool confirmationMode = false;
  bool footerFocused = false;
  std::string title;
  std::vector<std::string> ownedStrings;
  OptionLabels borrowedLabels;
  OptionLabels labels() const {
    return borrowedLabels.read ? borrowedLabels : OptionLabels(ownedStrings, disabledOptions);
  }
  std::vector<bool> disabledOptions;
  int selectedIndex = 0;
  mutable int firstOptionIndex = -1;
  int touchDownOptionIndex = -1;
  TouchTarget touchDownTarget = TouchTarget::None;
  std::function<void(int)> onSelectCallback;
  std::function<void()> onSaveCallback;
  std::function<void()> onCancelCallback;
  Note popupNote;
  std::vector<Note> optionNotes;
  bool skipPostSelectionUpdate_ = false;
  int primaryOptionIndex = -1;
  int inertOptionIndex = -1;
  int dividerAfterOption = -1;
  bool selectionArrow = false;
  ButtonNavigator buttonNavigator;
  mutable Layout layout;
  mutable bool layoutValid = false;

  const Note& selectedNote() const {
    return selectedIndex >= 0 && selectedIndex < static_cast<int>(optionNotes.size()) ? optionNotes[selectedIndex]
                                                                                      : popupNote;
  }

  void activate(int currentIndex) {
    inertOptionIndex = -1;
    optionNotes.clear();
    layoutValid = false;
    firstOptionIndex = -1;
    touchDownOptionIndex = -1;
    touchDownTarget = TouchTarget::None;
    if (!borrowedLabels.read) disabledOptions.assign(ownedStrings.size(), false);
    footerFocused = false;
    skipPostSelectionUpdate_ = false;
    if (labels().empty()) {
      active = false;
      onSelectCallback = nullptr;
      selectedIndex = 0;
      return;
    }

    const int count = static_cast<int>(labels().size());
    if (currentIndex < 0) {
      selectedIndex = 0;
    } else if (currentIndex >= count) {
      selectedIndex = count - 1;
    } else {
      selectedIndex = currentIndex;
    }
    active = true;
  }

  void prepareStandardShow() {
    borrowedLabels = {};
    confirmationMode = false;
    footerFocused = false;
    onSaveCallback = nullptr;
    onCancelCallback = nullptr;
    primaryOptionIndex = -1;
    dividerAfterOption = -1;
    selectionArrow = false;
  }

  void activateSelection(MappedInputManager& input, const std::function<void()>& requestUpdate,
                         const bool suppressRelease) {
    if (selectedIndex == inertOptionIndex) return;
    active = false;
    suppressSelectionRelease(input, suppressRelease);
    if (onSelectCallback) onSelectCallback(selectedIndex);
    requestUpdate();
  }

  void confirm(MappedInputManager& input, const std::function<void()>& requestUpdate, const bool suppressRelease) {
    active = false;
    suppressSelectionRelease(input, suppressRelease);
    if (onSaveCallback) onSaveCallback();
    requestUpdate();
  }

  void save(MappedInputManager& input, const std::function<void()>& requestUpdate, const bool suppressRelease) {
    if (isDisabled(selectedIndex) || selectedIndex == inertOptionIndex) return;
    active = false;
    suppressSelectionRelease(input, suppressRelease);
    if (onSelectCallback) onSelectCallback(selectedIndex);
    const bool skipUpdate = skipPostSelectionUpdate_;
    skipPostSelectionUpdate_ = false;
    if (!skipUpdate) requestUpdate();
  }

  void selectTouchOption(MappedInputManager& input, const std::function<void()>& requestUpdate) {
    if (confirmationMode) {
      activateSelection(input, requestUpdate, false);
    } else {
      save(input, requestUpdate, false);
    }
  }

  static void suppressSelectionRelease(MappedInputManager& input, const bool suppressRelease) {
    if (!suppressRelease) return;

    input.suppressNextConfirmRelease();
    // Some boards expose Power as Confirm directly. Consume its matching Power
    // release too, otherwise it can immediately re-run the shortcut that opened
    // this popup after the selection callback closes it.
    if (input.isPressed(MappedInputManager::Button::Power)) {
      input.suppressNextPowerRelease();
    }
  }

  void cancel(MappedInputManager& input, const std::function<void()>& requestUpdate, const bool suppressRelease) {
    active = false;
    if (suppressRelease) input.suppressNextBackRelease();
    if (onCancelCallback) onCancelCallback();
    requestUpdate();
  }

  bool isDisabled(const int index) const {
    return index >= 0 && index < static_cast<int>(labels().size()) && labels().isDisabled(index);
  }

  int firstEnabledIndex(const int start, const int direction) const {
    if (labels().empty()) return 0;
    const int count = static_cast<int>(labels().size());
    int index = std::clamp(start, 0, count - 1);
    for (int attempts = 0; attempts < count; ++attempts) {
      if (!isDisabled(index)) return index;
      index = (index + (direction < 0 ? count - 1 : 1)) % count;
    }
    return std::clamp(start, 0, count - 1);
  }

  void followSelection(const int visibleCount, const int count) {
    const int maxTop = std::max(0, count - visibleCount);
    int top = std::clamp(firstOptionIndex, 0, maxTop);
    if (selectedIndex < top) {
      top = selectedIndex;
    } else if (selectedIndex >= top + visibleCount) {
      top = selectedIndex - visibleCount + 1;
    }
    firstOptionIndex = std::clamp(top, 0, maxTop);
  }
};
