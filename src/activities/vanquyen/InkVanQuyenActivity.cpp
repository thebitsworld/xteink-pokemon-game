#include "InkVanQuyenActivity.h"

#if defined(CROSSINK_ENABLE_VANQUYEN)

#include <Bitmap.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <InkUi.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/vanquyen/VanQuyenActivity.h"
#include "components/InkTheme.h"
#include "components/TouchRegistry.h"
#include "vanquyen/VanQuyenNames.h"

namespace {

constexpr int T_GAME = 0;

}  // namespace

void InkVanQuyenActivity::onEnter() {
  Activity::onEnter();
  longHandled_ = inkTabKeyStillHeld(mappedInput);
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  load();
  requestUpdate();
}

void InkVanQuyenActivity::load() {
  card_ = {};
  loaded_ = vanquyen::deviceVanQuyenService().homeCard(card_);
  // What waits, one line per kind (the eggs together), counted as the tab's badge counts them.
  waiting_.clear();
  const auto& a = card_.attention;
  newsCount_ = a.hatched + a.newEggs + a.newPhapBao + a.encounters + (a.eggWaits ? 1 : 0) + (a.coDuyen ? 1 : 0) +
               (a.sectNews || a.candidate ? 1 : 0) + (a.field ? 1 : 0) + (a.discipleGifts ? 1 : 0);
  char line[96];
  const auto add = [&](const char* text) { waiting_.emplace_back(text); };
  if (a.hatched) {
    snprintf(line, sizeof(line), tr(STR_VQ_CARD_HATCHED), static_cast<unsigned>(a.hatched));
    add(line);
  }
  if (a.newEggs || a.eggWaits) {
    char eggs[48] = "";
    if (a.newEggs) snprintf(eggs, sizeof(eggs), tr(STR_VQ_CARD_NEW_EGGS), static_cast<unsigned>(a.newEggs));
    if (a.newEggs && a.eggWaits) {
      snprintf(line, sizeof(line), "%s \xC2\xB7 %s", eggs, tr(STR_VQ_CARD_EGG_WAITS));  // " · "
    } else {
      snprintf(line, sizeof(line), "%s", a.newEggs ? eggs : tr(STR_VQ_CARD_EGG_WAITS));
    }
    add(line);
  }
  if (a.encounters) {
    snprintf(line, sizeof(line), tr(STR_VQ_CARD_ENCOUNTERS), static_cast<unsigned>(a.encounters));
    add(line);
  }
  if (a.coDuyen) add(tr(STR_VQ_CARD_CO_DUYEN));
  if (a.newPhapBao) {
    snprintf(line, sizeof(line), tr(STR_VQ_CARD_NEW_PHAP_BAO), static_cast<unsigned>(a.newPhapBao));
    add(line);
  }
  if (a.sectNews) add(tr(STR_VQ_CARD_SECT));
  if (a.candidate) add(tr(STR_VQ_CARD_CANDIDATE));
  if (a.discipleGifts) add(tr(STR_VQ_CARD_DISCIPLE_GIFTS));
  if (a.field) add(tr(STR_VQ_CARD_FIELD));
  if (a.tower) add(tr(STR_VQ_CARD_TOWER));

  // The cave art: named by the portrait width (scripts/generate_vanquyen_art.py); the female look's when chosen and
  // on the card (PLAN 199).
  artW_ = artH_ = 0;
  const int artWidth = std::min(renderer.getScreenWidth(), renderer.getScreenHeight());
  snprintf(artPath_, sizeof(artPath_), "/vanquyen/dong-phu-nu-%d.bmp", artWidth);
  if (SETTINGS.vanQuyenLook != 1 || !Storage.exists(artPath_)) {
    snprintf(artPath_, sizeof(artPath_), "/vanquyen/dong-phu-%d.bmp", artWidth);
  }
  FsFile file;
  if (Storage.exists(artPath_) && Storage.openFileForRead("VQTAB", artPath_, file)) {
    Bitmap bitmap(file);
    if (bitmap.parseHeaders() == BmpReaderError::Ok) {
      artW_ = bitmap.getWidth();
      artH_ = bitmap.getHeight();
    }
    file.close();
  }
}

void InkVanQuyenActivity::openGame() {
  auto game = makeUniqueNoThrow<VanQuyenActivity>(renderer, mappedInput);
  if (!game) {
    LOG_ERR("VQTAB", "Could not allocate Van Quyen activity");
    return;
  }
  startActivityForResult(std::move(game), [this](const ActivityResult&) {
    renderer.setOrientation(GfxRenderer::Orientation::Portrait);  // the game may have turned the screen
    load();
    requestUpdate();
  });
}

void InkVanQuyenActivity::leave(const InkTab tab) {
  if (tab == InkTab::Today) {
    finish();  // Home is underneath
    return;
  }
  openInkTab(tab);
}

void InkVanQuyenActivity::loop() {
  int id = 0;
  if (mappedInput.wasTabTapped(id)) {
    if (id != static_cast<int>(InkTab::VanQuyen)) leave(static_cast<InkTab>(id));
    return;
  }
  if (mappedInput.wasItemTapped(id)) {
    openGame();
    return;
  }
  using Button = MappedInputManager::Button;
  const InkKeys keys = inkKeys(mappedInput, longHandled_, sidePager_);
  if (keys.tab) {
    leave(inkTabNeighbour(InkTab::VanQuyen, keys.tab));
    return;
  }
  if (keys.any()) return;  // one thing to pick: the button
  if (mappedInput.wasReleased(Button::Confirm)) {
    openGame();
    return;
  }
  if (mappedInput.wasReleased(Button::Back)) finish();
}

// The art file's lower part, dithered to black and white (a fast refresh, no grey session on a tab page): drawn whole
// at its own size with only its sides cut, shifted up so the window ends just above its bottom edge, then everything
// outside the window painted white again by the caller.
void InkVanQuyenActivity::drawArt(const int x, const int top, const int w, const int height) const {
  FsFile file;
  if (!Storage.openFileForRead("VQTAB", artPath_, file)) return;
  Bitmap bitmap(file, true);
  if (bitmap.parseHeaders() == BmpReaderError::Ok) {
    const float cropX = artW_ > w ? 1.0f - static_cast<float>(w) / static_cast<float>(artW_) : 0.0f;
    const int shownW = std::min(w, artW_);
    const int left = x + (w - shownW) / 2;
    const int bottomCut = artH_ / 40;  // the platform's edge stays in, the very last rows go
    // A window shorter than the cultivator starts just above his hair (46% down every size of the art), so a short
    // window shows the face and hands rather than the knees.
    const int srcTop = std::min(artH_ - bottomCut - height, artH_ * 46 / 100);
    const int artTop = top - srcTop;
    renderer.drawBitmap(bitmap, left, artTop, 0, 0, cropX, 0.0f);
    if (renderer.getRenderMode() == GfxRenderer::BW) renderer.preserveImagePolarity(left, top, shownW, height);
  }
  file.close();
}

void InkVanQuyenActivity::render(RenderLock&&) {
  const auto& t = inkTheme(renderer);
  auto& touch = TouchRegistry::getInstance();
  renderer.clearScreen();

  const int screenW = renderer.getScreenWidth();
  const int x = t.margin;
  const int w = screenW - 2 * t.margin;
  const int ring = t.touch ? 0 : t.focusGap + t.focus;
  const int btnH = inkGameButtonHeight(renderer);
  const int capH = renderer.getLineHeight(t.caption.id);
  const int secH = renderer.getLineHeight(t.secondary.id);
  const int bodyH = renderer.getLineHeight(t.body.id);
  const int cardTitleH = renderer.getLineHeight(t.cardTitle.id);
  const int under = t.gap / 3;
  const int titleBottom = inkContentTop(renderer) + renderer.getLineHeight(t.title.id) + t.gap / 2;
  const int contentBottom = inkContentBottom(renderer);
  const int btnY = contentBottom - t.gap / 2 - ring - btnH;

  // --- Layout: the info under the art, the waiting lines, then the art takes what is left ---
  const bool fresh = !loaded_ || card_.fresh;
  const int infoH = t.pad + (fresh ? cardTitleH : cardTitleH + under + secH) + t.pad;
  const int lineCount = std::max<int>(1, static_cast<int>(waiting_.size()));
  const int cardTop = titleBottom + t.gap / 2;
  const int avail = btnY - t.gap - cardTop;
  const int minArt = artH_ > 0 ? std::max(ink::mm(t, 20.0f), artH_ * 2 / 5) : 0;
  const auto artFor = [&](const int lines) {
    return avail - (infoH + 2 * t.border + (artH_ > 0 ? t.border : 0)) - t.gap - (capH + under + lines * bodyH);
  };
  int lines = lineCount;
  while (lines > 1 && artFor(lines) < minArt) --lines;
  int artHeight = artH_ > 0 ? std::clamp(artFor(lines), 0, artH_ - artH_ / 40) : 0;
  if (artHeight < ink::mm(t, 10.0f)) artHeight = 0;  // too short to show anything: the card keeps the text only

  // The art first: what it draws outside its window is painted white before the rest goes on.
  const int artTop = cardTop + t.border;
  if (artHeight > 0) {
    drawArt(x + t.border, artTop, w - 2 * t.border, artHeight);
    renderer.fillRect(0, 0, screenW, artTop, false);
    renderer.fillRect(0, artTop + artHeight, screenW, renderer.getScreenHeight() - artTop - artHeight, false);
    renderer.fillRect(0, artTop, x + t.border, artHeight, false);
    renderer.fillRect(x + w - t.border, artTop, screenW - (x + w - t.border), artHeight, false);
  }

  drawInkStatusBar(renderer);
  if (!t.touch) {
    const char* hints[4] = {tr(STR_BACK), tr(STR_OPEN), inkFrontHintPrev(), inkFrontHintNext()};
    ink::keyHints(renderer, t, hints);
  }
  drawInkTabs(renderer, InkTab::VanQuyen);
  ink::screenTitle(renderer, t, inkContentTop(renderer), tr(STR_VANQUYEN));

  // --- The card: art, a rule, the realm and its stage ---
  const int infoTop = artTop + artHeight + (artHeight > 0 ? t.border : 0);
  const int cardH = infoTop + infoH + t.border - cardTop;
  renderer.drawRoundedRect(x, cardTop, w, cardH, t.border, t.radius, true);
  if (artHeight > 0) renderer.fillRect(x, artTop + artHeight, w, t.border, true);
  touch.add(Rect{x, cardTop, w, cardH}, T_GAME, TouchRegistry::Item);
  {
    const int ix = x + t.pad, iw = w - 2 * t.pad;
    int iy = infoTop + t.pad;
    if (fresh) {
      ink::textFit(renderer, t.body, ix, iy + (cardTitleH - bodyH) / 2, tr(STR_VQ_CARD_START), iw);
    } else {
      // The realm left; the tower record and the hộ pháp on the right, as room allows.
      char side[64] = "";
      if (card_.towerBest > 0) {
        snprintf(side, sizeof(side), tr(STR_VQ_CARD_TOWER_REC), static_cast<unsigned>(card_.towerBest));
      }
      if (card_.hasHoPhap) {
        char beast[40];
        snprintf(beast, sizeof(beast), "%s Lv %u", vqtext::speciesName(card_.hoPhap.species),
                 static_cast<unsigned>(card_.hoPhap.level));
        if (side[0]) {
          char both[64];
          snprintf(both, sizeof(both), "%s \xC2\xB7 %s", side, beast);
          snprintf(side, sizeof(side), "%s", both);
        } else {
          snprintf(side, sizeof(side), "%s", beast);
        }
      }
      const char* realm = vqtext::realmName(card_.realm);
      const ink::Font realmFont{t.cardTitle.id, EpdFontFamily::BOLD};
      const int realmW = ink::textFit(renderer, realmFont, ix, iy, realm, iw);
      const int sideRoom = iw - realmW - t.gap;
      if (side[0] && sideRoom > ink::mm(t, 8.0f)) {
        const int sw = std::min(ink::textWidth(renderer, t.secondary, side), sideRoom);
        ink::textFit(renderer, t.secondary, ix + iw - sw, iy + (cardTitleH - secH), side, sw);
      }
      iy += cardTitleH + under;
      if (card_.realm >= vanquyen::LAST_REALM) {
        const char* title = vqtext::lifeTitle(card_.lives);
        if (title[0]) ink::textFit(renderer, t.secondary, ix, iy, title, iw);
      } else {
        char stage[32];
        vqtext::subStageName(card_.realm, card_.subStage, stage, sizeof(stage));
        const int permille = card_.stageSize == 0
                                 ? 1000
                                 : static_cast<int>(1000ull * std::min(card_.stageProgress, card_.stageSize) /
                                                    card_.stageSize);
        char percent[8];
        snprintf(percent, sizeof(percent), "%d%%", permille / 10);
        const int sw = stage[0] ? ink::textWidth(renderer, t.secondary, stage) : 0;
        if (stage[0]) ink::text(renderer, t.secondary, ix, iy, stage);
        const int pw = ink::textWidth(renderer, t.secondary, percent);
        const int barX = ix + (sw ? sw + t.pad : 0);
        const int barW = ix + iw - pw - t.pad - barX;
        if (barW > t.gap) {
          const int barH = ink::mm(t, 1.4f);
          ink::progressBar(renderer, t, barX, iy + secH / 2 - barH / 2, barW, barH, permille);
        }
        ink::text(renderer, t.secondary, ix + iw - pw, iy, percent);
      }
    }
  }

  // --- What waits ---
  int y = cardTop + cardH + t.gap;
  {
    char label[48];
    if (newsCount_ > 0) {
      snprintf(label, sizeof(label), "%s (%d)", tr(STR_INK_WAITING), newsCount_);
    } else {
      snprintf(label, sizeof(label), "%s", tr(STR_INK_WAITING));
    }
    ink::overline(renderer, t, x, y, label);
    y += capH + under;
    if (waiting_.empty()) {
      ink::textFit(renderer, t.secondary, x, y + (bodyH - secH) / 2, tr(STR_INK_ROAD_QUIET), w);
    } else {
      const int total = static_cast<int>(waiting_.size());
      const bool cut = total > lines;
      const int shown = cut ? lines - 1 : total;
      for (int i = 0; i < shown; ++i) {
        drawInkBulletLine(renderer, x, y, w, waiting_[i].c_str());
        y += bodyH;
      }
      if (cut) {
        char more[32];
        snprintf(more, sizeof(more), tr(STR_VQ_CARD_MORE), static_cast<unsigned>(total - shown));
        drawInkBulletLine(renderer, x, y, w, more);
      }
    }
  }

  char buttonLabel[48];
  snprintf(buttonLabel, sizeof(buttonLabel), tr(STR_INK_PLAY_GAME), tr(STR_VANQUYEN));
  drawInkGameButton(renderer, x, btnY, w, buttonLabel, !t.touch);
  touch.add(Rect{x, btnY, w, btnH}, T_GAME, TouchRegistry::Item);
  renderer.displayBuffer();
}

#endif
