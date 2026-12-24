// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "linux/control.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <zlib.h>

#include <cerrno>
#include <cstdio>
#include <cstring>

#include "linux/sys.h"

namespace {
int g_listen = -1;

void put_u32(std::string* s, uint32_t v) {
  s->push_back(static_cast<char>(v >> 24));
  s->push_back(static_cast<char>(v >> 16));
  s->push_back(static_cast<char>(v >> 8));
  s->push_back(static_cast<char>(v));
}

void png_chunk(std::string* out, const char* type, const std::string& data) {
  put_u32(out, static_cast<uint32_t>(data.size()));
  const std::string td = std::string(type, 4) + data;
  out->append(td);
  put_u32(out, static_cast<uint32_t>(crc32(0, reinterpret_cast<const Bytef*>(td.data()), static_cast<uInt>(td.size()))));
}

bool write_all(int fd, const char* p, size_t n) {
  while (n > 0) {
    const ssize_t w = write(fd, p, n);
    if (w < 0 && errno == EINTR) continue;
    if (w <= 0) return false;
    p += w;
    n -= static_cast<size_t>(w);
  }
  return true;
}
}  // namespace

const std::string& control_path() {
  static const std::string p = [] {
    if (const char* e = getenv("HOMESPEAK_SCREEN_CONTROL"); e != nullptr && *e != '\0') return std::string(e);
    if (const char* r = getenv("RUNTIME_DIRECTORY"); r != nullptr && *r != '\0') return std::string(r) + "/control.sock";
    return std::string("/run/homespeak-screen/control.sock");
  }();
  return p;
}

void control_begin() {
  const std::string& path = control_path();
  if (path.size() >= sizeof(sockaddr_un::sun_path)) return;
  unlink(path.c_str());
  g_listen = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  if (g_listen < 0) return;
  sockaddr_un sa{};
  sa.sun_family = AF_UNIX;
  std::strncpy(sa.sun_path, path.c_str(), sizeof(sa.sun_path) - 1);
  const mode_t old = umask(0177);  // 0600: the service user only
  const bool ok = bind(g_listen, reinterpret_cast<sockaddr*>(&sa), sizeof(sa)) == 0 && listen(g_listen, 4) == 0;
  umask(old);
  if (!ok) {
    logf("[ctl] can't listen on %s: %s", path.c_str(), strerror(errno));
    close(g_listen);
    g_listen = -1;
    return;
  }
  chmod(path.c_str(), 0600);
  logf("[ctl] control socket %s", path.c_str());
}

void control_poll(const std::function<std::string(const std::string&)>& handle) {
  if (g_listen < 0) return;
  for (int i = 0; i < 4; ++i) {
    const int fd = accept4(g_listen, nullptr, nullptr, SOCK_CLOEXEC);
    if (fd < 0) return;
    // One line, read with a short wait: the client writes it at once.
    std::string line;
    char c;
    const uint32_t start = millis();
    while (line.size() < 512 && millis() - start < 500) {
      pollfd p{fd, POLLIN, 0};
      if (poll(&p, 1, 100) <= 0) continue;
      const ssize_t n = read(fd, &c, 1);
      if (n <= 0 || c == '\n') break;
      line.push_back(c);
    }
    const std::string reply = handle(line);
    // Blocking for the reply (a screenshot is a few hundred KB; the client reads it at once).
    const int flags = fcntl(fd, F_GETFL);
    fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
    timeval tv{2, 0};
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    write_all(fd, reply.data(), reply.size());
    close(fd);
  }
}

int control_client(const std::string& cmd) {
  const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  sockaddr_un sa{};
  sa.sun_family = AF_UNIX;
  std::strncpy(sa.sun_path, control_path().c_str(), sizeof(sa.sun_path) - 1);
  if (fd < 0 || connect(fd, reinterpret_cast<sockaddr*>(&sa), sizeof(sa)) != 0) {
    fprintf(stderr, "homespeak-screen: can't reach the app at %s: %s\n", control_path().c_str(), strerror(errno));
    return 2;
  }
  const std::string line = cmd + "\n";
  write_all(fd, line.data(), line.size());
  char buf[65536];
  ssize_t n;
  while ((n = read(fd, buf, sizeof(buf))) > 0) {
    if (!write_all(1, buf, static_cast<size_t>(n))) break;
  }
  close(fd);
  return 0;
}

std::string png_rgb565(const uint16_t* px, int w, int h) {
  std::string raw;
  raw.reserve(static_cast<size_t>(w * 3 + 1) * h);
  for (int y = 0; y < h; ++y) {
    raw.push_back('\0');  // filter: none
    for (int x = 0; x < w; ++x) {
      const uint16_t c = px[y * w + x];
      raw.push_back(static_cast<char>(((c >> 11) & 0x1F) * 255 / 31));
      raw.push_back(static_cast<char>(((c >> 5) & 0x3F) * 255 / 63));
      raw.push_back(static_cast<char>((c & 0x1F) * 255 / 31));
    }
  }
  uLongf zlen = compressBound(static_cast<uLong>(raw.size()));
  std::string z(zlen, '\0');
  if (compress2(reinterpret_cast<Bytef*>(&z[0]), &zlen, reinterpret_cast<const Bytef*>(raw.data()),
                static_cast<uLong>(raw.size()), 6) != Z_OK) {
    return "";
  }
  z.resize(zlen);
  std::string out("\x89PNG\r\n\x1a\n", 8);
  std::string ihdr;
  put_u32(&ihdr, static_cast<uint32_t>(w));
  put_u32(&ihdr, static_cast<uint32_t>(h));
  ihdr += std::string("\x08\x02\x00\x00\x00", 5);  // 8-bit RGB
  png_chunk(&out, "IHDR", ihdr);
  png_chunk(&out, "IDAT", z);
  png_chunk(&out, "IEND", "");
  return out;
}
