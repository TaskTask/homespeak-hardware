// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// The card through ESP-IDF's own SPI SD driver, without mounting: its identity, size and speed, then sector 0
// (partition table) and the first partition's boot sector, to name the filesystem. Read-only: sector reads only.
// Runs first in each pass, before anything else puts the card in a different state.
#pragma once
#include <Arduino.h>
#include <driver/sdspi_host.h>
#include <driver/spi_common.h>
#include <esp_heap_caps.h>
#include <sdmmc_cmd.h>

#include <cstring>

static void print_fs_name(const uint8_t* s, uint32_t lba) {
  char oem[9] = {0}, fat16[9] = {0}, fat32[9] = {0};
  memcpy(oem, s + 3, 8);
  memcpy(fat16, s + 0x36, 8);
  memcpy(fat32, s + 0x52, 8);
  for (char* c : {oem, fat16, fat32})
    for (int i = 0; i < 8; ++i) if (c[i] < 0x20 || c[i] > 0x7E) c[i] = '.';
  const char* kind = strncmp(oem, "EXFAT", 5) == 0      ? "exFAT (not supported by this build's FatFs)"
                     : strncmp(fat32, "FAT32", 5) == 0  ? "FAT32"
                     : strncmp(fat16, "FAT", 3) == 0    ? "FAT12/16"
                     : strncmp(oem, "NTFS", 4) == 0     ? "NTFS"
                                                        : "unknown";
  Serial.printf("[sd]   sector %u: signature %02X%02X, OEM \"%s\", FAT16 tag \"%s\", FAT32 tag \"%s\" -> %s\n",
                (unsigned)lba, s[510], s[511], oem, fat16, fat32, kind);
}

static void idf_probe(int cs, int mosi, int sck, int miso) {
  Serial.println("[sd] IDF sdspi (no mount):");
  spi_bus_config_t bus = {};
  bus.mosi_io_num = mosi;
  bus.miso_io_num = miso;
  bus.sclk_io_num = sck;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.max_transfer_sz = 4096;
  esp_err_t e = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
  if (e != ESP_OK) { Serial.printf("[sd]   spi_bus_initialize: %s\n", esp_err_to_name(e)); return; }
  sdmmc_host_t host = SDSPI_HOST_DEFAULT();
  host.max_freq_khz = SDMMC_FREQ_DEFAULT;  // 20 MHz
  sdspi_device_config_t dev = SDSPI_DEVICE_CONFIG_DEFAULT();
  dev.gpio_cs = static_cast<gpio_num_t>(cs);
  dev.host_id = SPI2_HOST;
  sdspi_dev_handle_t h;
  e = sdspi_host_init();
  if (e == ESP_OK || e == ESP_ERR_INVALID_STATE) e = sdspi_host_init_device(&dev, &h);
  if (e != ESP_OK) {
    Serial.printf("[sd]   sdspi init: %s\n", esp_err_to_name(e));
    spi_bus_free(SPI2_HOST);
    return;
  }
  host.slot = h;
  sdmmc_card_t card;
  e = sdmmc_card_init(&host, &card);
  if (e != ESP_OK) {
    Serial.printf("[sd]   sdmmc_card_init: %s (0x%x)\n", esp_err_to_name(e), e);
  } else {
    Serial.printf("[sd]   card \"%s\", %s, %llu MB (%u sectors of %u B), %u kHz\n", card.cid.name,
                  (card.ocr & (1 << 30)) ? "SDHC/SDXC" : "SDSC",
                  ((uint64_t)card.csd.capacity * card.csd.sector_size) >> 20, (unsigned)card.csd.capacity,
                  (unsigned)card.csd.sector_size, (unsigned)card.max_freq_khz);
    uint8_t* s = static_cast<uint8_t*>(heap_caps_malloc(512, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    if (s != nullptr && sdmmc_read_sectors(&card, s, 0, 1) == ESP_OK) {
      const bool mbr = s[510] == 0x55 && s[511] == 0xAA && (s[0] != 0xEB && s[0] != 0xE9);
      if (!mbr) {
        Serial.println("[sd]   sector 0 is a boot sector (no partition table)");
        print_fs_name(s, 0);
      } else {
        uint32_t first = 0;
        for (int i = 0; i < 4; ++i) {
          const uint8_t* p = s + 0x1BE + 16 * i;
          uint32_t start, count;
          memcpy(&start, p + 8, 4);
          memcpy(&count, p + 12, 4);
          if (p[4] == 0) continue;
          Serial.printf("[sd]   partition %d: type 0x%02X, start %u, %u MB\n", i + 1, p[4], (unsigned)start,
                        (unsigned)((uint64_t)count * 512 >> 20));
          if (first == 0) first = start;
        }
        if (first != 0 && sdmmc_read_sectors(&card, s, first, 1) == ESP_OK) print_fs_name(s, first);
      }
    } else {
      Serial.println("[sd]   sector 0 read failed");
    }
    heap_caps_free(s);
  }
  sdspi_host_remove_device(h);
  sdspi_host_deinit();
  spi_bus_free(SPI2_HOST);
}
