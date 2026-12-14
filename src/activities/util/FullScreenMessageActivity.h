#pragma once

#include "activities/Activity.h"

class FullScreenMessageActivity final : public Activity {
  StrId title;
  StrId message;
  // xteink-pokemon: an optional second paragraph (what to do next), drawn below the message.
  StrId hint;
  bool hasHint;

 public:
  FullScreenMessageActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, StrId title, StrId message)
      : Activity("FullScreenMessage", renderer, mappedInput), title(title), message(message), hint(message),
        hasHint(false) {}
  FullScreenMessageActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, StrId title, StrId message,
                            StrId hint)
      : Activity("FullScreenMessage", renderer, mappedInput), title(title), message(message), hint(hint),
        hasHint(true) {}
  void onEnter() override;
};
