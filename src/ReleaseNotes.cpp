#include "ReleaseNotes.h"

#include <I18n.h>

#include <cstring>

namespace {
#define PATH_ITEM(path) path, static_cast<uint8_t>(sizeof(path) / sizeof(StrId))

constexpr StrId TAB_BAR_PATH[] = {StrId::STR_SETTINGS_TITLE, StrId::STR_CAT_DISPLAY, StrId::STR_TAB_BAR};
constexpr StrId HOME_STYLE_PATH[] = {StrId::STR_SETTINGS_TITLE, StrId::STR_CAT_DISPLAY, StrId::STR_CAROUSEL_STYLE};
#if CROSSINK_SCALABLE_FONTS
constexpr StrId TTF_PATH[] = {StrId::STR_SETTINGS_TITLE, StrId::STR_CAT_READER, StrId::STR_READER_FONT_OPTIONS,
                              StrId::STR_FONT_FAMILY};
#endif
constexpr StrId VOCAB_PATH[] = {StrId::STR_SETTINGS_TITLE, StrId::STR_CAT_READER, StrId::STR_SAVE_VOCABULARY};
constexpr StrId LIBRARY_PATH[] = {StrId::STR_TAB_LIBRARY, StrId::STR_MORE, StrId::STR_LIBRARY_VIEW};
constexpr StrId TEXT_SIZE_PATH[] = {StrId::STR_SETTINGS_TITLE, StrId::STR_CAT_DISPLAY, StrId::STR_UI_TEXT_SIZE};
constexpr StrId GUIDE_PATH[] = {StrId::STR_SETTINGS_TITLE, StrId::STR_CAT_SYSTEM, StrId::STR_UPDATES,
                                StrId::STR_WELCOME_GUIDE};
constexpr StrId REPORT_PATH[] = {StrId::STR_SETTINGS_TITLE, StrId::STR_CAT_SYSTEM, StrId::STR_ABOUT,
                                 StrId::STR_SUPPORT_EXPORT_SHORT};
static_assert(sizeof(GUIDE_PATH) / sizeof(StrId) <= RELEASE_NOTES_MAX_PATH);
static_assert(sizeof(REPORT_PATH) / sizeof(StrId) <= RELEASE_NOTES_MAX_PATH);
#if defined(CROSSINK_ENABLE_VANQUYEN)
constexpr StrId VANQUYEN_PATH[] = {StrId::STR_INK_APPS, StrId::STR_VANQUYEN};
#endif
}  // namespace

// What is new since 2.5.0 (CHANGELOG 2.6.0-2.13.x); a feature a reader does not have is left out.
const ReleaseNoteItem RELEASE_NOTES[] = {
    {StrId::STR_NOTES_V213_TABS_TITLE, StrId::STR_NOTES_V213_TABS_BODY, PATH_ITEM(TAB_BAR_PATH), nullptr},
#if defined(CROSSINK_ENABLE_VANQUYEN)
    {StrId::STR_VANQUYEN, StrId::STR_NOTES_V212_VANQUYEN_BODY, PATH_ITEM(VANQUYEN_PATH), nullptr},
#endif
    {StrId::STR_NOTES_V212_HOME_TITLE, StrId::STR_NOTES_V212_HOME_BODY, PATH_ITEM(HOME_STYLE_PATH), nullptr},
    {StrId::STR_NOTES_V212_LIBRARY_TITLE, StrId::STR_NOTES_V212_LIBRARY_BODY, PATH_ITEM(LIBRARY_PATH), nullptr},
#if CROSSINK_SCALABLE_FONTS
    {StrId::STR_NOTES_V213_TTF_TITLE, StrId::STR_NOTES_V213_TTF_BODY, PATH_ITEM(TTF_PATH), nullptr},
#endif
    {StrId::STR_SAVE_VOCABULARY, StrId::STR_NOTES_V213_VOCAB_BODY, PATH_ITEM(VOCAB_PATH), nullptr},
    {StrId::STR_NOTES_V212_TEXT_TITLE, StrId::STR_NOTES_V212_TEXT_BODY, PATH_ITEM(TEXT_SIZE_PATH), nullptr},
    {StrId::STR_WELCOME_GUIDE, StrId::STR_NOTES_V212_GUIDE_BODY, PATH_ITEM(GUIDE_PATH), nullptr},
    {StrId::STR_NOTES_V25_REPORT_TITLE, StrId::STR_NOTES_V25_REPORT_BODY, PATH_ITEM(REPORT_PATH), nullptr},
    {StrId::STR_RELEASE_NOTES_FULL_CHANGELOG, StrId::_COUNT, nullptr, 0, RELEASE_NOTES_CHANGELOG_URL},
};
const size_t RELEASE_NOTES_COUNT = sizeof(RELEASE_NOTES) / sizeof(RELEASE_NOTES[0]);

bool releaseNotesNeedLanguageUpdate() {
  for (size_t i = 0; i < RELEASE_NOTES_COUNT; ++i) {
    const ReleaseNoteItem& item = RELEASE_NOTES[i];
    if (!I18N.hasTranslation(item.title)) return true;
    if (item.body != StrId::_COUNT && !I18N.hasTranslation(item.body)) return true;
  }
  return false;
}

bool releaseNotesOfferLanguageUpdate(const char* preferredCode, const char* activeCode, const uint16_t updateTried) {
  if (!preferredCode || !activeCode || updateTried >= RELEASE_NOTES_REVISION) return false;
  if (!std::strcmp(preferredCode, "EN") || !I18n::supportedDownload(preferredCode)) return false;
  return std::strcmp(preferredCode, activeCode) != 0 || releaseNotesNeedLanguageUpdate();
}
