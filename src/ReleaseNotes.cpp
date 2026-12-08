#include "ReleaseNotes.h"

#include <I18n.h>

#include <cstring>

namespace {
#define PATH_ITEM(path) path, static_cast<uint8_t>(sizeof(path) / sizeof(StrId))

constexpr StrId NOTES_PATH[] = {StrId::STR_TAB_LIBRARY, StrId::STR_MORE, StrId::STR_BOOKMARKS_AND_CLIPPINGS};
constexpr StrId REPORT_PATH[] = {StrId::STR_SETTINGS_TITLE, StrId::STR_CAT_SYSTEM, StrId::STR_ABOUT,
                                 StrId::STR_SUPPORT_EXPORT_SHORT};
static_assert(sizeof(NOTES_PATH) / sizeof(StrId) <= RELEASE_NOTES_MAX_PATH);
static_assert(sizeof(REPORT_PATH) / sizeof(StrId) <= RELEASE_NOTES_MAX_PATH);
#if CROSSINK_AI
constexpr StrId AI_PATH[] = {StrId::STR_SETTINGS_TITLE, StrId::STR_CAT_APPS, StrId::STR_AI};
static_assert(sizeof(AI_PATH) / sizeof(StrId) <= RELEASE_NOTES_MAX_PATH);
#endif
#if CROSSINK_DESK && CROSSINK_REMINDERS
constexpr StrId REMINDERS_PATH[] = {StrId::STR_SETTINGS_TITLE, StrId::STR_CAT_APPS, StrId::STR_DESK_SETTINGS,
                                    StrId::STR_REMINDERS};
static_assert(sizeof(REMINDERS_PATH) / sizeof(StrId) <= RELEASE_NOTES_MAX_PATH);
#elif CROSSINK_DESK
constexpr StrId DESK_PATH[] = {StrId::STR_SETTINGS_TITLE, StrId::STR_CAT_APPS, StrId::STR_DESK_SETTINGS};
static_assert(sizeof(DESK_PATH) / sizeof(StrId) <= RELEASE_NOTES_MAX_PATH);
#endif
#if CROSSINK_AUDIOBOOK
constexpr StrId AUDIOBOOKS_PATH[] = {StrId::STR_INK_APPS, StrId::STR_AUDIOBOOKS};
static_assert(sizeof(AUDIOBOOKS_PATH) / sizeof(StrId) <= RELEASE_NOTES_MAX_PATH);
#endif
}  // namespace

// What is new since 2.3.0 (CHANGELOG 2.3.1-2.5.0); a feature a reader does not have is left out.
const ReleaseNoteItem RELEASE_NOTES[] = {
    {StrId::STR_NOTES_V25_SETTINGS_TITLE, StrId::STR_NOTES_V25_SETTINGS_BODY, nullptr, 0, nullptr},
    {StrId::STR_NOTES_V25_SEARCH_TITLE, StrId::STR_NOTES_V25_SEARCH_BODY, nullptr, 0, nullptr},
    {StrId::STR_NOTES_V25_NOTES_TITLE, StrId::STR_NOTES_V25_NOTES_BODY, PATH_ITEM(NOTES_PATH), nullptr},
#if CROSSINK_AI && CROSSINK_AI_VOICE
    {StrId::STR_NOTES_V25_AI_TITLE, StrId::STR_NOTES_V25_AI_BODY_PLUS, PATH_ITEM(AI_PATH), nullptr},
#elif CROSSINK_AI
    {StrId::STR_NOTES_V25_AI_TITLE, StrId::STR_NOTES_V25_AI_BODY, PATH_ITEM(AI_PATH), nullptr},
#endif
#if CROSSINK_DESK && CROSSINK_REMINDERS
    {StrId::STR_REMINDERS, StrId::STR_NOTES_V25_REMINDERS_BODY, PATH_ITEM(REMINDERS_PATH), nullptr},
#elif CROSSINK_DESK
    {StrId::STR_DESK_READING_STRIP, StrId::STR_NOTES_V25_DESK_BODY, PATH_ITEM(DESK_PATH), nullptr},
#endif
#if CROSSINK_AUDIOBOOK && CROSSINK_USB_AUDIO
    {StrId::STR_AUDIOBOOKS, StrId::STR_NOTES_V25_AUDIO_BODY_USB, PATH_ITEM(AUDIOBOOKS_PATH), nullptr},
#elif CROSSINK_AUDIOBOOK
    {StrId::STR_AUDIOBOOKS, StrId::STR_NOTES_V25_AUDIO_BODY, PATH_ITEM(AUDIOBOOKS_PATH), nullptr},
#endif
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
