#pragma once

#include <cstdint>
#include <fmt/base.h>
#include <fmt/core.h>
#include <fmt/format.h>
#include <nlohmann/json.hpp>
#include <unistd.h>

enum Props : uint64_t {
  PROP_TITLE = 1,
  PROP_PAUSE = 2,
  PROP_IDLE = 3,
  PROP_DURATION = 4,
  PROP_TIME_POS = 5
};

struct DIR_INFO {
  std::string dir_name;
  bool is_file;
  int number_dirs;
  int number_files;
};

struct MPV_INFO {
  std::string title;
  bool paused = false, idle_active = false;
  double duration = 0.0, time_pos = 0.0;
  std::string cover_url;
} typedef mpv_curr_info;

struct MediaActivity {
  std::string title;
  std::string cover_url;
  std::string state_text;
  bool paused = false;
  double duration_sec = 0.0;
  double position_sec = 0.0;
};

inline std::string build_set_activity_json(const MediaActivity &m) {
  nlohmann::json activity = {
      {"details", m.title},
      {"state", m.state_text},
  };

  if (!m.cover_url.empty()) {
    activity["assets"] = {
        {"large_image", m.cover_url},
        {"large_text", m.title},
        {"small_image",
         "https://anilist.co/img/icons/android-chrome-512x512.png"},
        {"small_text", "トラッカー"},
    };
  }

  nlohmann::json payload = {
      {"cmd", "SET_ACTIVITY"},
      {"args",
       {
           {"pid", ::getpid()},
           {"activity", activity},
       }},
      {"nonce", "act-1"},
  };

  return payload.dump();
}
