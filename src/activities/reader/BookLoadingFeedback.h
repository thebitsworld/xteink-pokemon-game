#pragma once

class GfxRenderer;

// Passed by value through the loader/reader handoff. Check only between loading
// stages, while the framebuffer is available and before painting page contents.
class BookLoadingFeedback {
  bool pending = false;
  bool indexingShown = false;  // on the panel now: drawing it again would only cost a refresh
  // Replaces "Loading" and "Indexing" when set (Vạn Quyển's khai mở bí kíp).
  char message[64] = "";

 public:
  void start() {
    pending = true;
    indexingShown = false;
  }
  void setMessage(const char* text);
  void finish() {
    pending = false;
    indexingShown = false;
  }
  bool showIfPending(GfxRenderer& renderer);
  void showIndexing(GfxRenderer& renderer);
};
