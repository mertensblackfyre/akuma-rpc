#pragma once

#include <cstdint>
#include <string>

enum Props : uint64_t {
  PROP_TITLE = 1,
  PROP_PAUSE = 2,
  PROP_IDLE = 3,
  PROP_DURATION = 4,
  PROP_TIME_POS = 5
};

struct Mpv_Info {
  std::string title;
  bool paused = false, idle_active = false;
  double duration = 0.0, time_pos = 0.0;
  std::string cover_url;
  std::string state_text;
};

inline bool is_meaningful_change(const Mpv_Info &prev, const Mpv_Info &curr,
                                 uint64_t changed_prop) {
  if (changed_prop == PROP_TITLE) {
    return curr.title != prev.title;
  }
  if (changed_prop == PROP_PAUSE) {
    return curr.paused != prev.paused;
  }
  if (changed_prop == PROP_IDLE) {
    return curr.idle_active != prev.idle_active;
  }
  if (changed_prop == PROP_DURATION) {
    return curr.duration != prev.duration;
  }
  if (changed_prop == PROP_TIME_POS) {
    return std::abs(curr.time_pos - prev.time_pos) > 2.0;
  }
  return false;
}
