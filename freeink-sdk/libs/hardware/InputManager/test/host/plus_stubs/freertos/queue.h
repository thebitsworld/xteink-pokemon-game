#pragma once
#include <cstdint>
#include <cstring>
#include <deque>
#include <vector>

#include "FreeRTOS.h"
struct StaticQueue_t {};
struct FakeQueue {
  size_t capacity, itemSize;
  std::deque<std::vector<uint8_t>> items;
};
inline QueueHandle_t xQueueCreate(unsigned n, unsigned size) { return new FakeQueue{n, size, {}}; }
inline QueueHandle_t xQueueCreateStatic(unsigned n, unsigned size, uint8_t*, StaticQueue_t*) {
  return xQueueCreate(n, size);
}
inline int xQueueSend(QueueHandle_t q, const void* data, int) {
  auto& queue = *static_cast<FakeQueue*>(q);
  if (queue.items.size() == queue.capacity) return 0;
  const auto* bytes = static_cast<const uint8_t*>(data);
  queue.items.emplace_back(bytes, bytes + queue.itemSize);
  return pdTRUE;
}
inline int xQueueReceive(QueueHandle_t q, void* out, int) {
  auto& queue = *static_cast<FakeQueue*>(q);
  if (queue.items.empty()) return 0;
  std::memcpy(out, queue.items.front().data(), queue.itemSize);
  queue.items.pop_front();
  return pdTRUE;
}
inline void xQueueReset(QueueHandle_t q) { static_cast<FakeQueue*>(q)->items.clear(); }
inline void vQueueDelete(QueueHandle_t q) { delete static_cast<FakeQueue*>(q); }
