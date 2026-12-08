#pragma once

#if defined(CROSSINK_ENABLE_VANQUYEN)

#include <VanQuyenGame.h>

#include <string>

#include "activities/Activity.h"

// Động phủ: the cultivator's realm, linh khí, linh căn and the breakthrough
// (docs/development/vanquyen-plan.md). With the SD-card art in portrait it has
// two pages: the cave in 4-level gray with the main figures, and the details
// (reading rhythm, linh căn, công pháp). Without the art, or in landscape, one
// text page shows everything.
class VanQuyenActivity final : public Activity {
 public:
  VanQuyenActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("VanQuyen", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Page : uint8_t { Cave, Details };

  void reload();
  int drawLines(int fontId, int x, int y, int width, const char* text, int maxLines, bool bold = false);
  // Sections shared by the pages; each returns the height it used.
  int drawStage(int x, int y, int width, bool compact);
  int drawRhythm(int x, int y, int width);
  int drawRoots(int x, int y, int width);
  int drawCongPhap(int x, int y, int width);
  int drawGoal(int x, int y, int width, int maxLines, int fontId);
  void drawHeader(const char* title);
  void drawHints();
  // "Kiếp 2 · Tán Tiên" after a chuyển thế; false (nothing written) in the first life.
  bool lifeLine(char* out, size_t size) const;

  void renderText(bool clearGray);
  void renderDetails();
  // False when the art is missing or unreadable: render() then uses the text page.
  bool renderCave(const char* artPath);
  // The breakthrough screen (the whole storm); false without its art.
  bool renderBreakthrough(const char* artPath);

  vanquyen::State state_{};
  bool fresh_ = false;
  bool error_ = false;
  bool artShown_ = false;  // the last frame had the art (pages and gray cleanup)
  Page page_ = Page::Cave;
  std::string message_;       // shown once after a breakthrough or chuyển thế
  std::string messageTitle_;  // the big line over message_ on the breakthrough screen
  bool askRebirth_ = false;   // Chuyển thế pressed once: the next press confirms
};

#endif
