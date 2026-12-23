
#include <cstdint>
#include <cstdlib>
#include <fmt/base.h>

#include "connection.hh"
#include "mpv.hh"
#include <fmt/core.h>
#include <nlohmann/json.hpp>
#include <unistd.h>

class Discord {
public:
  struct MediaActivity {
    std::string title;
    std::string cover_url;
    std::string state_text;
    bool paused = false;
    double duration_sec = 0.0;
    double position_sec = 0.0;
  };

  inline int discord_rpc_handshake(UnixSocket *sock);
  inline int discord_rpc_set_activity(UnixSocket *sock, Mpv_Info info);

private:
  static inline std::string
  build_set_activity_json(const Discord::MediaActivity &m);
};

inline std::string
Discord::build_set_activity_json(const Discord::MediaActivity &m) {
  nlohmann::json activity = {
      {"details", m.title},
      {"state", m.state_text},
  };

  if (!m.cover_url.empty()) {
    activity["assets"] = {
        {"large_image", m.cover_url},
        {"large_text", m.title},
        {"small_image",
         "https://a.ltrbxd.com/logos/letterboxd-decal-dots-pos-rgb-500px.png"},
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

inline int Discord::discord_rpc_handshake(UnixSocket *sock) {
  sock->create();

  if (sock->state != ConnectionState::Connected) {
    fmt::println("Discord socket not connected, state = {}",
                 static_cast<int>(sock->state));
    return EXIT_FAILURE;
  }

  fmt::println("connected to discord rpc");
  std::string js =
      fmt::format(R"({{"v": 1, "client_id": "{}"}})", sock->client_id);

  Packet *p = (Packet *)sock->packet_builder(js, (uint32_t)Opcode::Handshake);

  sock->send(p);
  delete p;
  sock->read();

  if (sock->state != ConnectionState::Ready) {
    fmt::println("state isnt ready");
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}

inline int Discord::discord_rpc_set_activity(UnixSocket *sock, Mpv_Info info) {
  if (sock->state == ConnectionState::Disconnected) {
    return EXIT_FAILURE;
  }

  Discord::MediaActivity m;
  m.title = info.title;
  m.cover_url = info.cover_url;
  m.paused = info.paused;
  m.duration_sec = info.duration;
  m.position_sec = info.time_pos;

  if (info.paused == true) {
    m.state_text = "Paused";
  } else if (info.idle_active == true) {
    m.state_text = "Idle";
  } else {
    m.state_text = "Watching";
  }
  std::string js = build_set_activity_json(m);
  Packet *set_activity_js = sock->packet_builder(js, (uint32_t)Opcode::Frame);

  sock->send(set_activity_js);
  sock->read();

  delete set_activity_js;

  return EXIT_SUCCESS;
}
