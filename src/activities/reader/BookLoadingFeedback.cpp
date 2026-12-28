#include "BookLoadingFeedback.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <cstring>

#include "components/UITheme.h"

void BookLoadingFeedback::setMessage(const char* text) {
  std::strncpy(message, text != nullptr ? text : "", sizeof(message) - 1);
  message[sizeof(message) - 1] = '\0';
}

bool BookLoadingFeedback::showIfPending(GfxRenderer& renderer) {
  if (!renderer.hasFrameBuffer() || !pending) return false;
  finish();
  // A prior notice may have a different size or orientation. Replace its pixels.
  renderer.clearScreen();
  GUI.drawPopup(renderer, message[0] ? message : tr(STR_LOADING));
  return true;
}

void BookLoadingFeedback::showIndexing(GfxRenderer& renderer) {
  pending = false;
  if (!renderer.hasFrameBuffer() || indexingShown) return;
  indexingShown = true;
  renderer.clearScreen();
  GUI.drawPopup(renderer, message[0] ? message : tr(STR_INDEXING));
}
