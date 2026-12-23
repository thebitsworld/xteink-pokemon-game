#include "MetalioPlusLogic.h"

#include <cassert>
#include <cstdint>

int main() {
  uint8_t frame[13] = {0, 0, 2, 0x01, 0x23, 0x45, 0x67, 0, 0, 0x89, 0xAB, 0x56, 0x78};
  freeink::metalio_plus::Ft6336Contact first{};
  freeink::metalio_plus::Ft6336Contact second{};

  assert(freeink::metalio_plus::ft6336ReportedContacts(frame, sizeof(frame)) == 2);
  assert(freeink::metalio_plus::ft6336ContactAt(frame, sizeof(frame), 0, first));
  assert(first.active && first.id == 4 && first.x == 0x123 && first.y == 0x567);
  assert(freeink::metalio_plus::ft6336ContactAt(frame, sizeof(frame), 1, second));
  assert(second.active && second.id == 5 && second.x == 0x9AB && second.y == 0x678);
  assert(freeink::metalio_plus::ft6336ActiveContacts(frame, sizeof(frame)) == 2);

  frame[3] = 0x40;
  assert(freeink::metalio_plus::ft6336ContactAt(frame, sizeof(frame), 0, first));
  assert(!first.active && second.active);
  assert(freeink::metalio_plus::ft6336ActiveContacts(frame, sizeof(frame)) == 1);

  frame[9] = 0x40;
  assert(freeink::metalio_plus::ft6336ActiveContacts(frame, sizeof(frame)) == 0);
  assert(!freeink::metalio_plus::ft6336ContactAt(frame, 8, 1, second));
  assert(!freeink::metalio_plus::ft6336ContactAt(frame, sizeof(frame), 2, second));
}