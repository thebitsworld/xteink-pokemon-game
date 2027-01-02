// Metalio Plus: touch samples taken by the worker task and replayed by update(), however late.
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include <atomic>
#include <cstdio>
#define private public
#include <InputManager.h>
#undef private

static int failures = 0;
#define CHECK(x)                                      \
  do {                                                \
    if (!(x)) {                                       \
      std::printf("FAIL line %d: %s\n", __LINE__, #x); \
      ++failures;                                     \
    }                                                 \
  } while (0)

static auto& chip = sim::regs[0x38];

// What the chip reports: event 0 down, 1 lifted, 2 contact. rawY beyond 1215 is the key strip.
static void finger(const bool down, const unsigned x = 200, const unsigned y = 600) {
  chip[2] = down ? 1 : 0;
  chip[3] = static_cast<uint8_t>(((down ? 2 : 1) << 6) | (x >> 8));
  chip[4] = static_cast<uint8_t>(x);
  chip[5] = static_cast<uint8_t>(y >> 8);
  chip[6] = static_cast<uint8_t>(y);
}
static void sample(InputManager& input, const int count = 1) {
  for (int i = 0; i < count; ++i) {
    delay(10);
    input.captureTouchSample();
  }
}
static void tap(InputManager& input) {
  finger(true);
  sample(input, 3);
  finger(false);
  sample(input);
}
static int tapsIn(InputManager& input, const int updates) {
  int taps = 0;
  float x, y;
  for (int i = 0; i < updates; ++i) {
    input.update();
    taps += input.wasTouchTap(x, y);
  }
  return taps;
}

int main() {
  sim::reset();
  sim::present[0x38] = true;
  sim::regs[0x20][1] = 0xFF;  // no key down
  for (const auto& r : {std::pair<int, int>{0x80, 0x1E}, {0xA4, 0x01}, {0x88, 0x0A}, {0x86, 0x01}, {0x87, 0x1E}, {0x89, 0x28}})
    chip[r.first] = static_cast<uint8_t>(r.second);
  finger(false);
  InputManager input;
  input.begin();
  CHECK(input.hasTouch());
  CHECK(!input.touchQueue);  // the stub refuses the task: polled from the loop
  float x, y;
  unsigned long held;

  // Polled from the loop, a quick tap may be one sample only.
  delay(20);
  finger(true);
  input.update();
  finger(false);
  delay(20);
  input.update();
  CHECK(input.wasTouchTap(x, y));
  input.update();

  input.touchQueue = xQueueCreate(InputManager::TOUCH_QUEUE_LENGTH, sizeof(InputManager::BufferedTouchSample));

  // A tap read 1.2 s late stays a tap of its own length.
  tap(input);
  delay(1200);
  input.update();
  CHECK(input.wasTouchPressedAt(x, y));
  CHECK(!input.wasTouchLongPress(x, y));
  CHECK(input.isTouchTapCandidate(x, y, held) && held == 0);
  input.update();
  CHECK(!input.wasTouchLongPress(x, y));
  CHECK(input.wasTouchTap(x, y));
  CHECK(input.lastTouchHeldMs() == 30);
  CHECK(tapsIn(input, 3) == 0);

  // Every quick tap counts.
  tap(input);
  tap(input);
  tap(input);
  CHECK(tapsIn(input, 8) == 3);

  // A hold that began and ended while the loop was busy is still a hold.
  finger(true);
  sample(input, 60);
  finger(false);
  sample(input);
  input.update();
  input.update();
  CHECK(input.wasTouchLongPress(x, y));
  input.update();
  CHECK(input.wasTouchReleased());
  input.update();

  // One stray contact frame is not a tap, its release still shows.
  finger(true);
  sample(input);
  chip[2] = 0;
  sample(input);
  input.update();
  input.update();
  CHECK(input.wasTouchReleased() && !input.wasTouchTap(x, y));
  input.update();

  // Left key of the strip: held, then lifted.
  finger(true, 200, 1600);
  sample(input, 2);
  input.update();
  CHECK(input.coverKeyMask() == InputManager::COVER_KEY_LEFT);
  finger(false, 200, 1600);
  sample(input);
  input.update();
  CHECK(input.coverKeyMask() == 0);

  // A screen change: the tap not read yet is dropped, a finger still down does nothing until it lifts.
  tap(input);
  finger(true);
  sample(input, 2);
  CHECK(input.discardBufferedTouch());
  sample(input, 80);
  for (int i = 0; i < 4; ++i) {
    input.update();
    CHECK(!input.isTouchPressed() && !input.wasTouchPressed() && !input.wasTouchLongPress(x, y));
  }
  finger(false);
  sample(input);
  CHECK(tapsIn(input, 3) == 0);
  tap(input);
  CHECK(tapsIn(input, 3) == 1);

  // More than the queue holds: nothing old comes out, and nothing stays pressed.
  finger(true);
  sample(input, 3);
  input.update();
  CHECK(input.isTouchPressed());
  sample(input, InputManager::TOUCH_QUEUE_LENGTH + 10);
  finger(false);
  sample(input);
  CHECK(tapsIn(input, 3) == 0);
  CHECK(!input.isTouchPressed());
  sample(input);
  input.update();
  tap(input);
  CHECK(tapsIn(input, 3) == 1);

  // The chip's registers are still checked every 30 s.
  chip[0x80] = 0;
  delay(30000);
  sample(input);
  input.update();
  CHECK(chip[0x80] == 0x1E);

  // A chip stuck on garbage contacts when the screen changes: repaired, and touch works again.
  input.discardBufferedTouch();
  for (int r = 0; r <= 6; ++r) chip[r] = 1;
  chip[0x88] = 0;
  for (int i = 0; i < 110; ++i) {
    sample(input);
    input.update();
  }
  CHECK(chip[0x88] == 0x0A);
  chip[0] = chip[1] = 0;
  finger(false);
  sample(input);
  input.update();
  tap(input);
  CHECK(tapsIn(input, 3) == 1);

  // The chip's reset leaves no failed reads behind in the queue.
  sim::present[0x38] = false;
  finger(false);
  delay(3000);
  sample(input, 60);
  input.update();
  CHECK(input.touchWorkerPaused.load() == false);
  CHECK(static_cast<FakeQueue*>(input.touchQueue)->items.empty());
  sim::present[0x38] = true;
  tap(input);
  CHECK(tapsIn(input, 3) == 1);

  input.endBufferedTouch();
  CHECK(!input.touchQueue);
  if (failures == 0) std::puts("Metalio Plus touch OK");
  return failures ? 1 : 0;
}
