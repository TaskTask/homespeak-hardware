// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "linux/sys.h"

#include <fcntl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>

uint32_t millis() {
  static const uint64_t start = [] {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000u + ts.tv_nsec / 1000000u;
  }();
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<uint32_t>(static_cast<uint64_t>(ts.tv_sec) * 1000u + ts.tv_nsec / 1000000u - start);
}

uint32_t random32() {
  uint32_t r = 0;
  if (getrandom(&r, sizeof(r), 0) != sizeof(r)) r = static_cast<uint32_t>(rand()) ^ millis();
  return r;
}

void logf(const char* fmt, ...) {
  char buf[2048];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n < 0) return;
  if (n >= static_cast<int>(sizeof(buf))) n = sizeof(buf) - 1;
  while (n > 0 && buf[n - 1] == '\n') --n;
  buf[n] = '\n';
  fwrite(buf, 1, n + 1, stderr);
  fflush(stderr);
}

const std::string& state_dir() {
  static const std::string dir = [] {
    const char* env = getenv("HOMESPEAK_SCREEN_STATE");
    std::string d = env != nullptr && *env != '\0' ? env : "/var/lib/homespeak-screen";
    mkdir(d.c_str(), 0700);
    return d;
  }();
  return dir;
}

std::string state_path(const std::string& name) { return state_dir() + "/" + name; }

bool write_file_atomic(const std::string& path, const std::string& data, unsigned mode) {
  const std::string tmp = path + ".tmp";
  const int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, mode);
  if (fd < 0) return false;
  size_t off = 0;
  while (off < data.size()) {
    const ssize_t w = write(fd, data.data() + off, data.size() - off);
    if (w <= 0) {
      close(fd);
      unlink(tmp.c_str());
      return false;
    }
    off += static_cast<size_t>(w);
  }
  fchmod(fd, mode);
  const bool ok = fsync(fd) == 0;
  close(fd);
  if (!ok || rename(tmp.c_str(), path.c_str()) != 0) {
    unlink(tmp.c_str());
    return false;
  }
  return true;
}

bool read_file(const std::string& path, std::string* out, size_t max_bytes) {
  FILE* f = fopen(path.c_str(), "rb");
  if (f == nullptr) return false;
  out->clear();
  char buf[8192];
  size_t n;
  while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
    out->append(buf, n);
    if (out->size() > max_bytes) {
      fclose(f);
      return false;
    }
  }
  fclose(f);
  return true;
}
