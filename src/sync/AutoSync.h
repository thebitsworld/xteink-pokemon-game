#pragma once

#include <memory>
#include <string>

#include "KeptPosition.h"

// Syncs the reader starts by itself, both off by default (Settings > KOReader Sync > Automatic sync):
// - the position of a book as it opens and closes, on a task of its own, on readers with PSRAM (the X3 / X4 cannot
//   hold a book and a TLS connection at once);
// - Sync On Sleep, everything Sync Book sends for the book that was open, after the sleep screen, on every reader.
// Neither moves the page or overwrites a position another reader moved: those are kept (SyncParked) and asked about.
// What to do is decided in AutoSyncDecision.h.
namespace autosync {
// This reader can sync while a book is open.
bool backgroundSupported();

// The open book shows its page and nothing is kept for it: ask the server once. `percent` is 0..1.
void bookOpened(const std::string& path, float percent);
// The book closed; also what Sync On Sleep looks at.
void bookClosed(const std::string& path);
// A position the server has for the open book, once.
std::unique_ptr<KeptPosition::Offer> takeOffer(const std::string& path);

// Main loop, every pass. `idle`: a tab screen or an open book is on show and nobody has touched it for a moment.
void tick(bool idle);
bool running();
// Before anything else uses Wi-Fi: gives up and waits until the radio is let go (well under a second,
// 8 s at most while a connection is being made).
void stop();
// The screens that use Wi-Fi, by name.
bool usesWifi(const char* name);
// Before a screen opens (ActivityManager): stop() for the ones that use Wi-Fi.
void beforeScreen(const char* name);

// After the sleep screen: at most 30 s, less when Power is pressed.
void syncBeforeSleep();
}  // namespace autosync
