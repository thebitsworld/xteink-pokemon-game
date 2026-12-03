// No-op drawing for the popup's sheet: these tests check input and layout, not pixels.
#include <InkUi.h>

#include <string>

namespace ink {
int mm(const Theme& t, const float millimetres) { return static_cast<int>(millimetres * t.ppi / 25.4f + 0.5f); }
int textWidth(const GfxRenderer&, Font, const char* text) { return text ? static_cast<int>(std::string(text).size()) * 8 : 0; }
int textTopForCentre(const GfxRenderer&, Font, const int centreY) { return centreY - 10; }
void text(const GfxRenderer&, Font, int, int, const char*, bool) {}
int textFit(const GfxRenderer&, Font, int, int, const char*, int, bool) { return 0; }
void textCentred(const GfxRenderer&, Font, int, int, int, const char*, bool) {}
void radio(const GfxRenderer&, const Theme&, int, int, bool, bool) {}
void icon(const GfxRenderer&, Icon, int, int, int, int, bool) {}
int keyHints(const GfxRenderer&, const Theme&, const char* const[4], int) { return 0; }
}  // namespace ink
