#pragma once

#include <cstddef>

namespace UsbSerialFileTransfer {

// Bounded HTTP exchange during a foreground USB sync command. No passwords
// cross USB. context points to a failure flag, preventing reuse after framing loss.
int relaySyncHttp(void* context, const char* method, const char* endpoint, const char* payload, const char* inputPath,
                  char* response, size_t capacity, const char* outputPath);

enum class ProcessResult {
  None,
  SyncActivity,
  ScreenshotRequested,
  KeyRequested,  // CROSSINK_SERIAL_INPUT test builds: "CMD:KEY:<button>[:<hold ms>]", see keyRequest()
  TapRequested,  // CROSSINK_SERIAL_INPUT test builds: "CMD:TAP:<x>,<y>" in screen coordinates, see tapRequest()
  SwipeRequested,  // test builds: "CMD:SWIPE:<x1>,<y1>,<x2>,<y2>" in screen coordinates, see swipeRequest()
};

// The button and hold time of the last KeyRequested line (test builds only).
struct KeyRequest {
  char button[16] = {};
  unsigned holdMs = 80;
};
const KeyRequest& keyRequest();

// The point of the last TapRequested line (test builds only).
struct TapRequest {
  int x = 0;
  int y = 0;
  int holdMs = 0;  // "CMD:TAP:<x>,<y>,<ms>": 500 or more is a long press
};
const TapRequest& tapRequest();

// The start and end of the last SwipeRequested line (test builds only).
struct SwipeRequest {
  int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
};
const SwipeRequest& swipeRequest();

ProcessResult process(bool fileTransferAllowed);

// Register the native USB CDC overflow callback when the X4 Pro transport
// supports it. Other transports intentionally do nothing.
void registerUsbCdcOverflowHandler();

}  // namespace UsbSerialFileTransfer
