#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "FileBrowserActionActivity.h"
#include "PendingOverlayResume.h"

class GfxRenderer;
class MappedInputManager;
class Activity;

namespace BookActions {

std::vector<FileBrowserActionActivity::MenuItem> buildBookActionItems(const std::string& fullPath,
                                                                      bool includeRemoveFromRecents);
// EPUB: reboot into progress sync for this book. XTC: send its stats in place.
void syncProgress(GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& fullPath,
                  PendingOverlayResume returnResume);
bool hasClearableBookCache(const std::string& path);
// CBZ panel conversion (PLAN 147): runs a Start / Stop / Remove action chosen from a book's menu. False for any
// other action; else true, with the toast to show in `message`.
bool runComicConversionAction(FileBrowserAction action, const std::string& fullPath, const char*& message);
// Start: asks the conversion's options first (colors, reading direction, page layout), offered as last chosen
// (comic_convert::savedOptions; 4 grays, right to left and mix the first time), then queues the comic. `done` gets the toast to show, or nullptr when cancelled.
void chooseComicConversionOptions(Activity& host, GfxRenderer& renderer, MappedInputManager& mappedInput,
                                  const std::string& fullPath, const std::string& title,
                                  std::function<void(const char* message)> done);
bool canSendNearby(const std::string& path);
void clearFileMetadata(const std::string& fullPath);
bool clearBookCache(const std::string& fullPath);
bool deleteBookStats(const std::string& fullPath);
std::unique_ptr<Activity> createReadingStatsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                     const std::string& fullPath, const std::string& title);
bool resetBookReaderSettings(const std::string& fullPath);
std::vector<std::string> epubRenderModeOptions();
uint8_t epubRenderModeDisplayIndex(uint8_t renderMode);
uint8_t epubRenderModeForDisplayIndex(uint8_t displayIndex);
std::string confirmationHeading(StrId actionLabelId);
bool isBookCompleted(const std::string& fullPath);
// Read-only, log-quiet variant for list rows: never migrates cache folders or
// stats files, and skips books that have no cache folder.
bool isBookCompletedForList(const std::string& fullPath);
// For list filters: never opened (no book cache yet), opened, or marked finished. One or two SD reads, no parsing.
enum class ListReadState : uint8_t { Unread, Opened, Finished };
ListReadState readStateForList(const std::string& fullPath, bool* unsure = nullptr);
bool isBookStatsTrackingEnabled(const std::string& fullPath);
bool toggleBookStatsTracking(const std::string& fullPath, bool& enabled);
bool toggleBookCompleted(const std::string& fullPath, const std::string& displayName, bool& completed);
void drawToast(const GfxRenderer& renderer, const char* msg, const char* detail = nullptr);
enum class TouchscreenToggleSource { Button, FrontlightDrawer };
// Only drawer toggles need the Picco recovery hint and longer reading time.
void showTouchscreenToast(const GfxRenderer& renderer, bool readerContext, TouchscreenToggleSource source);

}  // namespace BookActions
