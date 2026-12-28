#pragma once
#include <cstddef>
#include <cstdint>
// Outside the class: it is a default-initialised static member there.
struct TestSyncLimits {
  uint32_t timeoutMs = 15000;
  bool (*cancelled)() = nullptr;
};
struct KOReaderSyncClient {
  static constexpr uint32_t MIN_FREE_HEAP_FOR_TLS = 35000;
  static constexpr uint32_t MIN_MAX_ALLOC_HEAP_FOR_TLS = 20000;
  using Limits = TestSyncLimits;
  static inline Limits limits;
  static bool cancelled() { return limits.cancelled && limits.cancelled(); }
  static bool readerId(char*, size_t) { return false; }
};
template <class Client, class Headers>
void applyCustomHttpHeaders(Client&, const Headers&) {}
