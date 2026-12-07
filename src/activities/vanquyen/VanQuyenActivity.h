#pragma once

#if defined(CROSSINK_ENABLE_VANQUYEN)

#include <VanQuyenGame.h>

#include <string>

#include "activities/Activity.h"

// Động phủ: the cultivator's realm, linh khí, linh căn and the breakthrough.
// First screen of Vạn Quyển (phase 1 of docs/development/vanquyen-plan.md);
// the ink-wash art comes in phase 2.
class VanQuyenActivity final : public Activity {
 public:
  VanQuyenActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("VanQuyen", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void reload();
  int drawLines(int fontId, int x, int y, int width, const char* text, int maxLines, bool bold = false);

  vanquyen::State state_{};
  bool fresh_ = false;
  bool error_ = false;
  std::string message_;  // shown once after a breakthrough
};

#endif
