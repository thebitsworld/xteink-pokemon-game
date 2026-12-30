#pragma once

#include <cstring>

// The names a link can reach an element by: its id, or the name of an <a> in books converted from older HTML
// (CrossInk #1041, by Julia Nguyen). Only the id counts for stylesheets.
struct AnchorAttributes {
  const char* id = nullptr;
  const char* legacyName = nullptr;

  AnchorAttributes(const char* tag, const char* const* atts) {
    const bool isA = strcmp(tag, "a") == 0;
    for (int i = 0; atts && atts[i]; i += 2) {
      if (strcmp(atts[i], "id") == 0) id = atts[i + 1];
      if (isA && strcmp(atts[i], "name") == 0 && atts[i + 1][0] != '\0') legacyName = atts[i + 1];
    }
  }

  const char* primary() const { return id && id[0] != '\0' ? id : legacyName; }
  bool matches(const char* anchor) const {
    return (id && strcmp(id, anchor) == 0) || (legacyName && strcmp(legacyName, anchor) == 0);
  }
};
