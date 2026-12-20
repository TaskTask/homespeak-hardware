// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "board/sd_card.h"

#include <Arduino.h>
#include <dirent.h>
#include <driver/sdspi_host.h>
#include <driver/spi_common.h>
#include <esp_vfs_fat.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sdmmc_cmd.h>
#include <sys/stat.h>

#include <atomic>
#include <cstdio>
#include <string>

namespace {

constexpr int kCs = 10, kMosi = 11, kSck = 12, kMiso = 13;
constexpr const char* kMount = "/sd";
constexpr const char* kDir = "/sd/nscache/photos";
constexpr uint32_t kRetryMs[] = {30000, 120000, 600000};  // then the last, again and again

// The task's result, read by the main loop.
enum : uint8_t { kIdle, kMounted, kNoCard, kNoFs };
std::atomic<uint8_t> g_result{kIdle};
std::atomic<bool> g_mounted{false};
TaskHandle_t g_task = nullptr;
sdmmc_card_t* g_card = nullptr;
bool g_bus = false;
const char* g_state = "not tried";

std::string path(const std::string& name) { return std::string(kDir) + "/" + name; }

// The cache's folder through the VFS (FatFs underneath).
class VfsFolder : public CacheFs {
 public:
  bool list(std::vector<std::pair<std::string, uint32_t>>* out) override {
    DIR* d = opendir(kDir);
    if (d == nullptr) return false;
    while (dirent* e = readdir(d)) {
      if (e->d_type == DT_DIR) continue;
      struct stat st;
      if (stat(path(e->d_name).c_str(), &st) != 0) continue;
      out->emplace_back(e->d_name, static_cast<uint32_t>(st.st_size));
    }
    closedir(d);
    return true;
  }
  bool append(const std::string& name, const uint8_t* p, size_t n) override {
    FILE* f = fopen(path(name).c_str(), "ab");
    if (f == nullptr) return false;
    const bool ok = fwrite(p, 1, n, f) == n;
    return fclose(f) == 0 && ok;
  }
  bool read(const std::string& name, uint8_t* out, size_t n) override {
    FILE* f = fopen(path(name).c_str(), "rb");
    if (f == nullptr) return false;
    const bool ok = fread(out, 1, n, f) == n;
    fclose(f);
    return ok;
  }
  bool rename(const std::string& from, const std::string& to) override {
    return ::rename(path(from).c_str(), path(to).c_str()) == 0;
  }
  bool remove(const std::string& name) override {
    const int r = ::remove(path(name).c_str());
    return r == 0 || errno == ENOENT;
  }
  uint64_t free_bytes() override {
    uint64_t total = 0, free_b = 0;
    if (esp_vfs_fat_info(kMount, &total, &free_b) != ESP_OK) return 0;
    return free_b;
  }
};
VfsFolder g_folder;

bool bus_up() {
  if (g_bus) return true;
  spi_bus_config_t bus = {};
  bus.mosi_io_num = kMosi;
  bus.miso_io_num = kMiso;
  bus.sclk_io_num = kSck;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.max_transfer_sz = 4096;
  g_bus = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) == ESP_OK;
  return g_bus;
}

uint8_t try_mount() {
  if (!bus_up()) return kNoCard;
  sdmmc_host_t host = SDSPI_HOST_DEFAULT();
  host.slot = SPI2_HOST;
  sdspi_device_config_t dev = SDSPI_DEVICE_CONFIG_DEFAULT();
  dev.gpio_cs = static_cast<gpio_num_t>(kCs);
  dev.host_id = SPI2_HOST;
  esp_vfs_fat_sdmmc_mount_config_t cfg = {};
  cfg.format_if_mount_failed = false;  // never: Ryan's rule
  cfg.max_files = 2;
  cfg.allocation_unit_size = 32 * 1024;
  const esp_err_t e = esp_vfs_fat_sdspi_mount(kMount, &host, &dev, &cfg, &g_card);
  if (e == ESP_FAIL) return kNoFs;  // the card answered, but holds no FAT filesystem
  if (e != ESP_OK) return kNoCard;
  mkdir("/sd/nscache", 0755);
  mkdir(kDir, 0755);
  struct stat st;
  if (stat(kDir, &st) != 0) {
    esp_vfs_fat_sdcard_unmount(kMount, g_card);
    g_card = nullptr;
    return kNoFs;  // read-only or otherwise unusable
  }
  return kMounted;
}

void task(void*) {
  size_t tries = 0;
  for (;;) {
    if (!g_mounted.load()) {
      const uint8_t r = try_mount();
      if (r == kMounted) g_mounted.store(true);
      g_result.store(r);
      if (r != kMounted) {
        const size_t i = tries < 3 ? tries : 2;
        ++tries;
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(kRetryMs[i]));
        continue;
      }
      tries = 0;
    }
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);  // until the main loop unmounts after a failure
  }
}

}  // namespace

void sd_card_begin() {
  if (!kHasSdCard || g_task != nullptr) return;
  // Core 0, below the main loop and Wi-Fi: a card that takes its time only delays itself.
  xTaskCreatePinnedToCore(task, "sdcard", 4096, nullptr, 1, &g_task, 0);
}

bool sd_card_loop(CardCache* cache) {
  if (!kHasSdCard || cache == nullptr) return false;
  const uint8_t r = g_result.exchange(kIdle);
  if (r == kMounted) {
    uint64_t total = 0, free_b = 0;
    esp_vfs_fat_info(kMount, &total, &free_b);
    if (cache->attach(&g_folder)) {
      g_state = "ready";
      Serial.printf("[card] mounted: %llu MB, %llu MB free; %u photos held\n", total >> 20, free_b >> 20,
                    static_cast<unsigned>(cache->held_count()));
    } else {
      g_state = "failed";
      Serial.println("[card] mounted, but its cache folder could not be read");
    }
    return true;
  }
  if (r == kNoCard || r == kNoFs) {
    const CardCache::Status s = r == kNoCard ? CardCache::kNoCard : CardCache::kUnsupported;
    const bool changed = cache->status() != s;
    if (changed) {
      Serial.println(r == kNoCard ? "[card] no card (or it does not answer): photos come over Wi-Fi"
                                  : "[card] the card has no FAT filesystem: left alone, photos come over Wi-Fi");
    }
    g_state = r == kNoCard ? "no card" : "no FAT filesystem";
    cache->detach(s);
    return changed;
  }
  if (g_mounted.load() && cache->status() == CardCache::kFailed) {
    // A read or write failed (the card pulled, or failing): unmount, and the task tries again later.
    Serial.println("[card] a read or write failed: unmounted, trying again later");
    esp_vfs_fat_sdcard_unmount(kMount, g_card);
    g_card = nullptr;
    g_mounted.store(false);
    g_state = "failed";
    cache->detach(CardCache::kNoCard);
    if (g_task != nullptr) xTaskNotifyGive(g_task);
    return true;
  }
  return false;
}

const char* sd_card_state() { return g_state; }
