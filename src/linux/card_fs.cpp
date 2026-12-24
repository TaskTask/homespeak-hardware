// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "linux/card_fs.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>

DirCacheFs::DirCacheFs(std::string dir) : dir_(std::move(dir)) {
  mkdir(dir_.c_str(), 0700);
  struct stat st{};
  ok_ = stat(dir_.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool DirCacheFs::list(std::vector<std::pair<std::string, uint32_t>>* out) {
  DIR* d = opendir(dir_.c_str());
  if (d == nullptr) return false;
  while (dirent* e = readdir(d)) {
    if (e->d_name[0] == '.') continue;
    struct stat st{};
    if (stat(path(e->d_name).c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
    out->emplace_back(e->d_name, static_cast<uint32_t>(st.st_size > 0xFFFFFFFF ? 0xFFFFFFFF : st.st_size));
  }
  closedir(d);
  return true;
}

bool DirCacheFs::append(const std::string& name, const uint8_t* p, size_t n) {
  const int fd = open(path(name).c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
  if (fd < 0) return false;
  size_t off = 0;
  while (off < n) {
    const ssize_t w = write(fd, p + off, n - off);
    if (w <= 0) {
      close(fd);
      return false;
    }
    off += static_cast<size_t>(w);
  }
  return close(fd) == 0;
}

bool DirCacheFs::read(const std::string& name, uint8_t* out, size_t n) {
  const int fd = open(path(name).c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return false;
  size_t off = 0;
  while (off < n) {
    const ssize_t r = ::read(fd, out + off, n - off);
    if (r <= 0) {
      close(fd);
      return false;
    }
    off += static_cast<size_t>(r);
  }
  close(fd);
  return true;
}

bool DirCacheFs::rename(const std::string& from, const std::string& to) {
  return ::rename(path(from).c_str(), path(to).c_str()) == 0;
}

bool DirCacheFs::remove(const std::string& name) { return unlink(path(name).c_str()) == 0 || errno == ENOENT; }

uint64_t DirCacheFs::free_bytes() {
  struct statvfs v{};
  if (statvfs(dir_.c_str(), &v) != 0) return 0;
  return static_cast<uint64_t>(v.f_bavail) * v.f_frsize;
}
