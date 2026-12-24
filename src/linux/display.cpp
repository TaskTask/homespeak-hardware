// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "linux/display.h"

#include <dirent.h>
#include <drm_fourcc.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <vector>

#include "linux/sys.h"

namespace {

std::vector<uint16_t> g_frame(static_cast<size_t>(kDisplayWidth) * kDisplayHeight);
lv_display_t* g_disp = nullptr;
bool g_headless = true;
std::string g_describe = "headless";

struct DumbBuf {
  uint32_t handle = 0, fb = 0, pitch = 0;
  uint64_t size = 0;
  uint8_t* map = nullptr;
};

struct Drm {
  int fd = -1;
  uint32_t conn = 0, crtc = 0;
  drmModeModeInfo mode{};
  DumbBuf buf[2];
  int front = 0;
  bool flip_pending = false;
} g_drm;

bool make_dumb(int fd, uint32_t w, uint32_t h, DumbBuf* b) {
  drm_mode_create_dumb c{};
  c.width = w;
  c.height = h;
  c.bpp = 16;
  if (drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &c) != 0) return false;
  b->handle = c.handle;
  b->pitch = c.pitch;
  b->size = c.size;
  const uint32_t handles[4] = {c.handle, 0, 0, 0}, pitches[4] = {c.pitch, 0, 0, 0}, offsets[4] = {0, 0, 0, 0};
  if (drmModeAddFB2(fd, w, h, DRM_FORMAT_RGB565, handles, pitches, offsets, &b->fb, 0) != 0) return false;
  drm_mode_map_dumb m{};
  m.handle = c.handle;
  if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &m) != 0) return false;
  void* p = mmap(nullptr, c.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, static_cast<off_t>(m.offset));
  if (p == MAP_FAILED) return false;
  b->map = static_cast<uint8_t*>(p);
  std::memset(b->map, 0, c.size);
  return true;
}

bool drm_try(const std::string& path) {
  const int fd = open(path.c_str(), O_RDWR | O_CLOEXEC);
  if (fd < 0) return false;
  drmModeRes* res = drmModeGetResources(fd);
  if (res == nullptr) {
    close(fd);
    return false;
  }
  drmModeConnector* conn = nullptr;
  for (int i = 0; i < res->count_connectors && conn == nullptr; ++i) {
    drmModeConnector* c = drmModeGetConnector(fd, res->connectors[i]);
    if (c != nullptr && c->connection == DRM_MODE_CONNECTED && c->count_modes > 0) {
      conn = c;
    } else if (c != nullptr) {
      drmModeFreeConnector(c);
    }
  }
  if (conn == nullptr) {
    drmModeFreeResources(res);
    close(fd);
    return false;
  }
  // The panel's own size if the output offers it (config.txt forces 1024x600 on the Pi), else its preferred mode.
  int pick = 0;
  for (int i = 0; i < conn->count_modes; ++i) {
    if (conn->modes[i].type & DRM_MODE_TYPE_PREFERRED) pick = i;
  }
  for (int i = 0; i < conn->count_modes; ++i) {
    if (conn->modes[i].hdisplay == kDisplayWidth && conn->modes[i].vdisplay == kDisplayHeight) {
      pick = i;
      break;
    }
  }
  g_drm.mode = conn->modes[pick];
  uint32_t crtc = 0;
  if (conn->encoder_id != 0) {
    if (drmModeEncoder* e = drmModeGetEncoder(fd, conn->encoder_id)) {
      crtc = e->crtc_id;
      drmModeFreeEncoder(e);
    }
  }
  for (int i = 0; i < conn->count_encoders && crtc == 0; ++i) {
    drmModeEncoder* e = drmModeGetEncoder(fd, conn->encoders[i]);
    if (e == nullptr) continue;
    for (int j = 0; j < res->count_crtcs; ++j) {
      if (e->possible_crtcs & (1u << j)) {
        crtc = res->crtcs[j];
        break;
      }
    }
    drmModeFreeEncoder(e);
  }
  const char* type = drmModeGetConnectorTypeName(conn->connector_type);
  char name[64];
  snprintf(name, sizeof(name), "%s-%u", type != nullptr ? type : "conn", conn->connector_type_id);
  g_drm.conn = conn->connector_id;
  drmModeFreeConnector(conn);
  drmModeFreeResources(res);
  if (crtc == 0) {
    close(fd);
    return false;
  }
  g_drm.fd = fd;
  g_drm.crtc = crtc;
  const uint32_t w = g_drm.mode.hdisplay, h = g_drm.mode.vdisplay;
  if (!make_dumb(fd, w, h, &g_drm.buf[0]) || !make_dumb(fd, w, h, &g_drm.buf[1])) {
    logf("[display] %s: can't make the frame buffers", path.c_str());
    close(fd);
    g_drm.fd = -1;
    return false;
  }
  if (drmModeSetCrtc(fd, crtc, g_drm.buf[0].fb, 0, 0, &g_drm.conn, 1, &g_drm.mode) != 0) {
    logf("[display] %s %s: can't take the output (%s); is X or another program on it?", path.c_str(), name,
         strerror(errno));
    close(fd);
    g_drm.fd = -1;
    return false;
  }
  g_drm.front = 0;
  const size_t slash = path.rfind('/');
  g_describe = path.substr(slash + 1) + " " + name + " " + std::to_string(w) + "x" + std::to_string(h) + "@" +
               std::to_string(g_drm.mode.vrefresh);
  return true;
}

void on_flip(int, unsigned, unsigned, unsigned, void*) { g_drm.flip_pending = false; }

void drm_wait_flip(int timeout_ms) {
  const uint32_t start = millis();
  while (g_drm.flip_pending && static_cast<int>(millis() - start) < timeout_ms) {
    pollfd p{g_drm.fd, POLLIN, 0};
    if (poll(&p, 1, timeout_ms) <= 0) break;
    drmEventContext ev{};
    ev.version = 2;
    ev.page_flip_handler = on_flip;
    drmHandleEvent(g_drm.fd, &ev);
  }
  g_drm.flip_pending = false;
}

// The finished frame to the back buffer, then flipped onto the output at the next vblank.
void drm_present() {
  drm_wait_flip(100);
  DumbBuf& b = g_drm.buf[1 - g_drm.front];
  const uint32_t w = std::min<uint32_t>(g_drm.mode.hdisplay, kDisplayWidth);
  const uint32_t h = std::min<uint32_t>(g_drm.mode.vdisplay, kDisplayHeight);
  for (uint32_t y = 0; y < h; ++y) {
    std::memcpy(b.map + y * b.pitch, &g_frame[y * kDisplayWidth], w * 2);
  }
  if (drmModePageFlip(g_drm.fd, g_drm.crtc, b.fb, DRM_MODE_PAGE_FLIP_EVENT, nullptr) == 0) {
    g_drm.flip_pending = true;
    g_drm.front = 1 - g_drm.front;
  } else if (drmModeSetCrtc(g_drm.fd, g_drm.crtc, b.fb, 0, 0, &g_drm.conn, 1, &g_drm.mode) == 0) {
    g_drm.front = 1 - g_drm.front;  // no flip (lost the output a moment): set it outright
  }
}

void flush_cb(lv_display_t* disp, const lv_area_t*, uint8_t*) {
  if (!g_headless && lv_display_flush_is_last(disp)) drm_present();
  lv_display_flush_ready(disp);
}

// ---- touch ----
int g_touch_fd = -1;
std::string g_touch_path, g_touch_want, g_touch_name;
input_absinfo g_ax{}, g_ay{};
bool g_mt = false;
int g_tx = 0, g_ty = 0;
bool g_down = false;
uint32_t g_touch_retry = 0;

bool has_bit(const unsigned long* bits, int b) { return (bits[b / (8 * sizeof(long))] >> (b % (8 * sizeof(long)))) & 1; }

bool touch_try(const std::string& path) {
  const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0) return false;
  unsigned long ev[(EV_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {0};
  unsigned long abs[(ABS_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {0};
  unsigned long key[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {0};
  ioctl(fd, EVIOCGBIT(0, sizeof(ev)), ev);
  ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs)), abs);
  ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(key)), key);
  const bool st = has_bit(abs, ABS_X) && has_bit(abs, ABS_Y);
  const bool mt = has_bit(abs, ABS_MT_POSITION_X) && has_bit(abs, ABS_MT_POSITION_Y);
  if (!has_bit(ev, EV_ABS) || !(st || mt) || !has_bit(key, BTN_TOUCH)) {
    close(fd);
    return false;
  }
  g_mt = !st;
  ioctl(fd, EVIOCGABS(g_mt ? ABS_MT_POSITION_X : ABS_X), &g_ax);
  ioctl(fd, EVIOCGABS(g_mt ? ABS_MT_POSITION_Y : ABS_Y), &g_ay);
  char name[128] = {0};
  ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
  g_touch_fd = fd;
  g_touch_path = path;
  g_touch_name = name;
  g_down = false;
  logf("[touch] %s (%s): x %d-%d, y %d-%d%s", path.c_str(), name, g_ax.minimum, g_ax.maximum, g_ay.minimum,
       g_ay.maximum, g_mt ? ", multitouch" : "");
  return true;
}

void touch_find() {
  if (!g_touch_want.empty()) {
    touch_try(g_touch_want);
    return;
  }
  DIR* d = opendir("/dev/input");
  if (d == nullptr) return;
  std::vector<std::string> names;
  while (dirent* e = readdir(d)) {
    if (strncmp(e->d_name, "event", 5) == 0) names.emplace_back(e->d_name);
  }
  closedir(d);
  std::sort(names.begin(), names.end());
  for (const auto& n : names) {
    if (touch_try("/dev/input/" + n)) return;
  }
}

int scale(int v, const input_absinfo& a, int size) {
  const int range = a.maximum - a.minimum;
  if (range <= 0) return 0;
  const int p = (v - a.minimum) * (size - 1) / range;
  return p < 0 ? 0 : (p >= size ? size - 1 : p);
}

}  // namespace

bool display_open(bool drm, const std::string& device) {
  if (drm) {
    if (!device.empty()) {
      g_headless = !drm_try(device);
    } else {
      for (int i = 0; i < 4 && g_headless; ++i) g_headless = !drm_try("/dev/dri/card" + std::to_string(i));
    }
    if (g_headless) return false;
  }
  g_disp = lv_display_create(kDisplayWidth, kDisplayHeight);
  lv_display_set_color_format(g_disp, LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(g_disp, flush_cb);
  lv_display_set_buffers(g_disp, g_frame.data(), nullptr, static_cast<uint32_t>(g_frame.size() * 2),
                         LV_DISPLAY_RENDER_MODE_DIRECT);
  logf("[display] %s", g_describe.c_str());
  return true;
}

bool display_headless() { return g_headless; }
std::string display_describe() { return g_describe; }
const uint16_t* display_frame() { return g_frame.data(); }

void touch_open(const std::string& device) {
  g_touch_want = device;
  touch_find();
  if (g_touch_fd < 0) logf("[touch] no touch panel found yet; looking again every 5 s");
}

bool touch_read(int16_t* x, int16_t* y) {
  if (g_touch_fd < 0) {
    if (millis() - g_touch_retry > 5000) {
      g_touch_retry = millis();
      touch_find();
    }
    *x = static_cast<int16_t>(g_tx);
    *y = static_cast<int16_t>(g_ty);
    return false;
  }
  input_event ev[64];
  for (;;) {
    const ssize_t n = read(g_touch_fd, ev, sizeof(ev));
    if (n < 0) {
      if (errno == EAGAIN || errno == EINTR) break;
      logf("[touch] %s went away (%s)", g_touch_path.c_str(), strerror(errno));
      close(g_touch_fd);
      g_touch_fd = -1;
      g_down = false;
      g_touch_retry = millis();
      break;
    }
    if (n == 0) break;
    for (size_t i = 0; i < static_cast<size_t>(n) / sizeof(input_event); ++i) {
      const input_event& e = ev[i];
      if (e.type == EV_KEY && e.code == BTN_TOUCH) g_down = e.value != 0;
      if (e.type == EV_ABS) {
        if (e.code == (g_mt ? ABS_MT_POSITION_X : ABS_X)) g_tx = scale(e.value, g_ax, kDisplayWidth);
        if (e.code == (g_mt ? ABS_MT_POSITION_Y : ABS_Y)) g_ty = scale(e.value, g_ay, kDisplayHeight);
      }
    }
  }
  *x = static_cast<int16_t>(g_tx);
  *y = static_cast<int16_t>(g_ty);
  return g_down;
}

std::string touch_describe() { return g_touch_fd >= 0 ? g_touch_path + " (" + g_touch_name + ")" : "none"; }
