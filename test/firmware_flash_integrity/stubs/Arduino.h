#pragma once
inline unsigned delayCalls = 0;
inline void delay(unsigned) { ++delayCalls; }
