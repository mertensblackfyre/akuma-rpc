#include "include/anime.h"
#include "include/connection.h"
#include "include/discord.h"
#include "include/utils.h"
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <fmt/base.h>
#include <mpv/client.h>
#include <mutex>
#include <string>
#include <thread>

struct RpcSession {
  std::atomic<bool> stop{false};
  std::mutex mtx;
  std::condition_variable cv;
  bool dirty = false;
  MPV_INFO pending;
};

static bool is_meaningful_change(const MPV_INFO &prev, const MPV_INFO &curr,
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

static std::string format_display_details(const MPV_INFO &info,
                                          const ParsedMedia &parsed,
                                          const AnimeMetadata &meta) {
  if (!meta.matched_title.empty()) {
    if (parsed.episode > 0) {
      return fmt::format("{} - S{:02d}E{:02d}", meta.matched_title,
                         parsed.season, parsed.episode);
    }
    return meta.matched_title;
  }
  if (!parsed.title.empty()) {
    if (parsed.episode > 0) {
      return fmt::format("{} - S{:02d}E{:02d}", parsed.title, parsed.season,
                         parsed.episode);
    }
    return parsed.title;
  }
  return info.title;
}

static void ipc_worker_loop(RpcSession &session, UnixSocket &sock,
                            AnimeResolver &resolver) {
  if (discord_rpc_handshake(&sock) != 0) {
    return;
  }

  std::string last_title;
  ParsedMedia current_parsed;
  AnimeMetadata current_meta;

  while (true) {
    MPV_INFO next_info;
    bool has_update = false;

    {
      std::unique_lock<std::mutex> lock(session.mtx);
      session.cv.wait(lock, [&] {
        return session.stop.load(std::memory_order_acquire) || session.dirty;
      });

      if (session.stop.load(std::memory_order_acquire)) {
        break;
      }

      if (session.dirty) {
        next_info = session.pending;
        session.dirty = false;
        has_update = true;
      }
    }

    if (!has_update) {
      continue;
    }

    if (next_info.title != last_title) {
      last_title = next_info.title;
      if (last_title.empty()) {
        current_parsed = {};
        current_meta = {};
      } else {
        current_parsed = AnimeResolver::parse_filename(last_title);
        current_meta = resolver.resolve(last_title);
      }
    }

    MPV_INFO activity_info = next_info;
    activity_info.cover_url = current_meta.cover_url;
    std::string formatted =
        format_display_details(next_info, current_parsed, current_meta);
    if (!formatted.empty()) {
      activity_info.title = formatted;
    }

    if (sock.state == ConnectionState::Ready) {
      discord_rpc_set_activity(&sock, activity_info);
    }
  }
}

extern "C" int mpv_open_cplugin(mpv_handle *handle) {
  RpcSession session;
  UnixSocket sock;
  AnimeResolver resolver;

  mpv_observe_property(handle, PROP_TITLE, "media-title", MPV_FORMAT_STRING);
  mpv_observe_property(handle, PROP_PAUSE, "pause", MPV_FORMAT_FLAG);
  mpv_observe_property(handle, PROP_IDLE, "idle-active", MPV_FORMAT_FLAG);
  mpv_observe_property(handle, PROP_DURATION, "duration", MPV_FORMAT_DOUBLE);
  mpv_observe_property(handle, PROP_TIME_POS, "time-pos", MPV_FORMAT_DOUBLE);

  std::thread worker(ipc_worker_loop, std::ref(session), std::ref(sock),
                     std::ref(resolver));

  MPV_INFO info;
  MPV_INFO last_queued;
  bool have_queued_once = false;

  while (true) {
    mpv_event *event = mpv_wait_event(handle, -1);
    if (!event) {
      continue;
    }

    if (event->event_id == MPV_EVENT_SHUTDOWN) {
      break;
    }

    if (event->event_id != MPV_EVENT_PROPERTY_CHANGE) {
      continue;
    }

    auto *prop = static_cast<mpv_event_property *>(event->data);
    if (!prop) {
      continue;
    }

    switch (event->reply_userdata) {
    case PROP_TITLE:
      if (prop->format == MPV_FORMAT_STRING && prop->data) {
        auto *s = *static_cast<const char *const *>(prop->data);
        info.title = s ? s : "";
      } else if (prop->format == MPV_FORMAT_NONE) {
        info.title.clear();
      }
      break;

    case PROP_PAUSE:
      if (prop->format == MPV_FORMAT_FLAG && prop->data) {
        info.paused = (*static_cast<const int *>(prop->data)) != 0;
      } else if (prop->format == MPV_FORMAT_NONE) {
        info.paused = false;
      }
      break;

    case PROP_IDLE:
      if (prop->format == MPV_FORMAT_FLAG && prop->data) {
        info.idle_active = (*static_cast<const int *>(prop->data)) != 0;
      } else if (prop->format == MPV_FORMAT_NONE) {
        info.idle_active = false;
      }
      break;

    case PROP_DURATION:
      if (prop->format == MPV_FORMAT_DOUBLE && prop->data) {
        info.duration = *static_cast<const double *>(prop->data);
      } else if (prop->format == MPV_FORMAT_NONE) {
        info.duration = 0.0;
      }
      break;

    case PROP_TIME_POS:
      if (prop->format == MPV_FORMAT_DOUBLE && prop->data) {
        info.time_pos = *static_cast<const double *>(prop->data);
      } else if (prop->format == MPV_FORMAT_NONE) {
        info.time_pos = 0.0;
      }
      break;
    }

    if (!have_queued_once ||
        is_meaningful_change(last_queued, info, event->reply_userdata)) {
      {
        std::lock_guard<std::mutex> lock(session.mtx);
        session.pending = info;
        session.dirty = true;
      }
      last_queued = info;
      have_queued_once = true;
      session.cv.notify_one();
    }
  }

  session.stop.store(true, std::memory_order_release);
  session.cv.notify_all();
  if (worker.joinable()) {
    worker.join();
  }

  return EXIT_SUCCESS;
}
