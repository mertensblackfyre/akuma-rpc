#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <endian.h>
#include <fmt/base.h>
#include <fmt/core.h>
#include <fmt/format.h>
#include <nlohmann/json.hpp>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define BUFFER_SIZE 4096

#ifdef MSG_NOSIGNAL
static int MsgFlags = MSG_NOSIGNAL;
#else
static int MsgFlags = 0;
#endif

enum class Opcode : uint32_t {
  Handshake = 0,
  Frame = 1,
  Close = 2,
  Ping = 3,
  Pong = 4,
};

enum class ConnectionState : int {
  Disconnected = 0,
  Connected = 1,
  Ready = 2,
};

struct Packet {
  uint32_t op = 0;
  std::string payload;
  size_t len = payload.size();
};

class UnixSocket {
private:
  int fd = -1;

public:
  ConnectionState state = ConnectionState::Disconnected;
  const char *client_id = "1574438305502855208";
  UnixSocket() = default;
  ~UnixSocket() { close(); }

  UnixSocket(const UnixSocket &) = delete;
  UnixSocket &operator=(const UnixSocket &) = delete;

  UnixSocket(UnixSocket &&other) noexcept : fd(std::exchange(other.fd, -1)) {}

  inline bool create();
  inline bool close();
  inline Packet *packet_builder(std::string payload, uint32_t opcode);
  inline bool send(const Packet *packet);
  inline bool read();
};

bool UnixSocket::create() {

  std::string dir = "/tmp";
  const char *xdg_runtime_dir = std::getenv("XDG_RUNTIME_DIR");
  if (xdg_runtime_dir != nullptr)
    dir = std::string(xdg_runtime_dir) + "/app/com.discordapp.Discord";

  for (int i = 0; i < 10; ++i) {
    std::string path = fmt::format("{}/discord-ipc-{}", dir, i);
    if (path.size() >= sizeof(sockaddr_un::sun_path))
      continue;

    int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
      fmt::println(stderr, "socket() failed: {}", std::strerror(errno));
      ::close(fd);
      return false;
    }

    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, path.c_str(), path.size() + 1);

    if (::connect(fd, reinterpret_cast<const sockaddr *>(&address),
                  sizeof(address)) == 0) {

      state = ConnectionState::Connected;
      this->fd = fd;
      return true;
    }
    ::close(fd);
  }
  return false;
};

static bool recv_exact(int fd, void *dst, size_t n) {
  auto *p = static_cast<char *>(dst);
  size_t total = 0;
  while (total < n) {
    ssize_t r = ::recv(fd, p + total, n - total, MsgFlags);
    if (r == 0) {
      fmt::println("peer closed the connection");
      ::close(fd);
      return false;
    }
    if (r < 0) {
      if (errno == EAGAIN || errno == EWOULDBLOCK) {
        fmt::println("no data available yet");
        return total == 0;
      }
      perror("recv");
      return false;
    }
    total += static_cast<size_t>(r);
  }
  return true;
}

bool UnixSocket::read() {

  if (fd == -1) {
    return false;
  }

  uint32_t opcode = 0;
  uint32_t len = 0;

  if (!recv_exact(fd, &opcode, sizeof(uint32_t))) {
    if (fd >= 0) {
      ::close(fd);
      fd = -1;
      state = ConnectionState::Disconnected;
    }
    return false;
  }

  if (!recv_exact(fd, &len, sizeof(uint32_t))) {
    if (fd >= 0) {
      ::close(fd);
      fd = -1;
      state = ConnectionState::Disconnected;
    }
    return false;
  }

  std::string payload(len, '\0');
  if (len > 0 && !recv_exact(fd, payload.data(), len)) {
    if (fd >= 0) {
      ::close(fd);
      fd = -1;
      state = ConnectionState::Disconnected;
    }
    return false;
  }

  try {
    auto js_payload = nlohmann::json::parse(payload);

    if (js_payload.contains("evt") && js_payload["evt"].is_string()) {
      std::string evt = js_payload["evt"].get<std::string>();
      if (evt == "READY")
        state = ConnectionState::Ready;
    }
  } catch (const nlohmann::json::exception &e) {
    fmt::println("JSON error: {}", e.what());
  }

  return true;
}

bool UnixSocket::send(const Packet *packet) {

  size_t offset = 0;
  uint32_t len = static_cast<uint32_t>(packet->payload.size());
  size_t total_size = (sizeof(uint32_t) * 2) + len;
  char *buffer = static_cast<char *>(std::malloc(total_size));

  if (buffer == nullptr) {
    perror("error malloc()");
    exit(EXIT_FAILURE);
  }

  std::memcpy(buffer + offset, &packet->op, sizeof(packet->op));
  offset += sizeof(packet->op);
  std::memcpy(buffer + offset, &len, sizeof(len));
  offset += sizeof(len);
  std::memcpy(buffer + offset, packet->payload.data(), len);
  offset += len;

  ssize_t sent_bytes = ::send(fd, buffer, offset, MSG_NOSIGNAL);
  std::free(buffer);
  if (sent_bytes < 0) {
    ::close(fd);
    return false;
  }
  return true;
}

inline Packet *UnixSocket::packet_builder(std::string payload,
                                          uint32_t opcode) {
  Packet *packet = new Packet{};
  packet->op = (uint32_t)opcode;
  packet->payload = std::move(payload);
  packet->len = packet->payload.size();
  return packet;
}

bool UnixSocket::close() {
  if (fd < 0)
    return true;
  int rc = ::close(fd);
  fd = -1;

  state = ConnectionState::Disconnected;
  return rc == 0;
}
