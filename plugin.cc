#include "include/connection.hh"
#include "include/discord.hh"
#include "include/media.hh"
#include "include/mpv.hh"
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <fmt/base.h>
#include <fmt/format.h>
#include <functional>
#include <memory>
#include <mpv/client.h>
#include <mutex>
#include <string>
#include <thread>

struct Session {
  std::atomic<bool> stop{false};
  std::mutex mtx;
  std::condition_variable cv;
  bool dirty = false;
  Mpv_Info pending;
};

static void discord_worker(Session &s, Discord &discord, UnixSocket &sock) {

  fmt::println("worker: starting, state = {}", static_cast<int>(sock.state));
  if (discord.discord_rpc_handshake(&sock) != 0) {
    fmt::println("worker: handshake failed, state = {}",
                 static_cast<int>(sock.state));
    return;
  }

  MediaResolver media;
  std::string last_title;
  std::unique_ptr<MediaResolver::MediaDetails> m;

  while (true) {
    Mpv_Info activity_info;

    {
      std::unique_lock<std::mutex> lock(s.mtx);
      s.cv.wait(lock, [&] {
        return s.stop.load(std::memory_order_acquire) || s.dirty;
      });

      if (s.stop.load(std::memory_order_acquire)) {
        break;
      }

      activity_info = s.pending;
      s.dirty = false;
    }

    if (activity_info.title != last_title) {
      last_title = activity_info.title;
      if (!last_title.empty()) {
        m = media.resolve(last_title);
        if (m)
          media.eps_season_resolve(last_title, *m);
      }
    }

    if (m && !m->title.empty()) {
      if (!m->poster_path.empty())
        activity_info.cover_url =
            "https://image.tmdb.org/t/p/original" + m->poster_path;

      activity_info.title = m->title;

      if (m->media_type == "tv")
        activity_info.state_text =
            fmt::format("Season {}, Episode {}", m->season, m->epsoide);
    }

    if (sock.state == ConnectionState::Ready) {
      discord.discord_rpc_set_activity(&sock, activity_info);
    }
  }
};

extern "C" int mpv_open_cplugin(mpv_handle *handle) {
  UnixSocket sock;
  Discord discord;
  Session s;

  mpv_observe_property(handle, PROP_TITLE, "media-title", MPV_FORMAT_STRING);
  mpv_observe_property(handle, PROP_PAUSE, "pause", MPV_FORMAT_FLAG);
  mpv_observe_property(handle, PROP_IDLE, "idle-active", MPV_FORMAT_FLAG);
  mpv_observe_property(handle, PROP_DURATION, "duration", MPV_FORMAT_DOUBLE);
  mpv_observe_property(handle, PROP_TIME_POS, "time-pos", MPV_FORMAT_DOUBLE);
  Mpv_Info info;
  Mpv_Info last_queued;

  std::thread worker(discord_worker, std::ref(s), std::ref(discord),
                     std::ref(sock));

  while (true) {
    mpv_event *event = mpv_wait_event(handle, -1);
    if (event->event_id == MPV_EVENT_SHUTDOWN)
      break;
    if (event->event_id != MPV_EVENT_PROPERTY_CHANGE)
      continue;

    auto *prop = static_cast<mpv_event_property *>(event->data);
    if (!prop)
      continue;

    switch (event->reply_userdata) {
    case PROP_TITLE:
      if (prop->format == MPV_FORMAT_STRING && prop->data) {
        auto *str = *static_cast<const char *const *>(prop->data);
        info.title = str ? str : "";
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

    if (is_meaningful_change(last_queued, info, event->reply_userdata)) {
      {
        std::lock_guard<std::mutex> lock(s.mtx);
        s.pending = info;
        s.dirty = true;
      }
      last_queued = info;
      s.cv.notify_one();
    }
  }

  {
    std::lock_guard<std::mutex> lock(s.mtx);
    s.stop.store(true, std::memory_order_release);
  }
  s.cv.notify_one();

  if (worker.joinable()) {
    worker.join();
  }

  return EXIT_SUCCESS;
}
