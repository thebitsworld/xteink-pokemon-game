#include "ReleaseNotes.h"

#include <I18n.h>

#include <cstring>

namespace {
constexpr StrId LANGUAGES_PATH[] = {StrId::STR_SETTINGS_TITLE, StrId::STR_CAT_SYSTEM, StrId::STR_SYSTEM_DEVICE,
                                    StrId::STR_DOWNLOAD_LANGUAGES};
#if CROSSINK_AI
constexpr StrId AI_PATH[] = {StrId::STR_SETTINGS_TITLE, StrId::STR_CAT_SYSTEM, StrId::STR_AI};
static_assert(sizeof(AI_PATH) / sizeof(StrId) <= RELEASE_NOTES_MAX_PATH);
#endif
#if CROSSINK_DESK
constexpr StrId DESK_PATH[] = {StrId::STR_SETTINGS_TITLE, StrId::STR_CAT_SYSTEM, StrId::STR_DESK_SETTINGS};
static_assert(sizeof(DESK_PATH) / sizeof(StrId) <= RELEASE_NOTES_MAX_PATH);
#endif
#if CROSSINK_BLUETOOTH
constexpr StrId BLUETOOTH_PATH[] = {StrId::STR_SETTINGS_TITLE, StrId::STR_CAT_SYSTEM, StrId::STR_BLUETOOTH};
static_assert(sizeof(BLUETOOTH_PATH) / sizeof(StrId) <= RELEASE_NOTES_MAX_PATH);
#endif
static_assert(sizeof(LANGUAGES_PATH) / sizeof(StrId) <= RELEASE_NOTES_MAX_PATH);
}  // namespace

// xteink-pokemon's notes; a feature a reader does not have is left out.
const ReleaseNoteItem RELEASE_NOTES[] = {
    {StrId::STR_NOTES_FORK_UI_TITLE, StrId::STR_NOTES_FORK_UI_BODY, nullptr, 0, nullptr},
#if CROSSINK_AI
    {StrId::STR_NOTES_FORK_AI_TITLE, StrId::STR_NOTES_FORK_AI_BODY, AI_PATH, sizeof(AI_PATH) / sizeof(StrId), nullptr},
#endif
#if CROSSINK_DESK
    {StrId::STR_NOTES_FORK_DESK_TITLE, StrId::STR_NOTES_FORK_DESK_BODY, DESK_PATH, sizeof(DESK_PATH) / sizeof(StrId),
     nullptr},
#endif
#if CROSSINK_BLUETOOTH
    {StrId::STR_NOTES_FORK_BT_TITLE, StrId::STR_NOTES_FORK_BT_BODY, BLUETOOTH_PATH,
     sizeof(BLUETOOTH_PATH) / sizeof(StrId), nullptr},
#endif
    {StrId::STR_NOTES_FORK_LANG_TITLE, StrId::STR_NOTES_FORK_LANG_BODY, LANGUAGES_PATH,
     sizeof(LANGUAGES_PATH) / sizeof(StrId), nullptr},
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
