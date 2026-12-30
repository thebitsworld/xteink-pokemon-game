#pragma once
struct PowerManagerStub {
  void setPowerSaving(bool) {}
};
inline PowerManagerStub powerManager;
