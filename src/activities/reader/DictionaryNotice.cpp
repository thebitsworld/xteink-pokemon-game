#include "DictionaryNotice.h"

#include <Arduino.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <I18n.h>

#include "activities/home/BookActions.h"

namespace DictionaryNotice {

bool dictionaryFolderPresent() {
  char resolved[32];
  for (const char* candidate : {"/.dictionaries", "/dictionaries"}) {
    if (FsHelpers::resolveRootDirectoryIgnoreCase(candidate, resolved, sizeof(resolved))) return true;
  }
  return false;
}

void show(const GfxRenderer& renderer) {
  if (dictionaryFolderPresent()) {
    BookActions::drawToast(renderer, tr(STR_DICT_NO_DICT_SET), tr(STR_DICT_CHOOSE_HINT));
  } else {
    BookActions::drawToast(renderer, tr(STR_DICT_NONE_INSTALLED), tr(STR_DICT_INSTALL_HINT));
  }
  delay(2500);
}

}  // namespace DictionaryNotice
