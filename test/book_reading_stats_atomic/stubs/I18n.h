#pragma once

inline constexpr int STR_STATS_LESS_THAN_MIN = 0;
inline constexpr int STR_DURATION_MINUTES = 1;
inline constexpr int STR_DURATION_HOURS_MINUTES = 2;
inline const char* tr(int id) {
  return id == STR_DURATION_MINUTES ? "%lu min" : id == STR_DURATION_HOURS_MINUTES ? "%luh %lu min" : "< 1 min";
}
