// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "board/loop_wdt.h"

#include <Arduino.h>
#include <esp_task_wdt.h>

namespace {
bool g_on = false;
}  // namespace

void loop_wdt_begin() {
  const esp_task_wdt_config_t cfg = {
      .timeout_ms = kLoopWdtTimeoutMs,
      .idle_core_mask = (1U << 0) | (1U << 1),
      .trigger_panic = true,
  };
  esp_err_t err = esp_task_wdt_reconfigure(&cfg);
  if (err == ESP_ERR_INVALID_STATE) err = esp_task_wdt_init(&cfg);  // not started by the IDF: start it
  if (err != ESP_OK) {
    Serial.printf("[wdt] task watchdog setup failed: %s\n", esp_err_to_name(err));
    return;
  }
  // Arduino's loopTask resets the watchdog before every loop() once enableLoopWDT() has subscribed it.
  enableLoopWDT();
  if (esp_task_wdt_status(nullptr) != ESP_OK) {
    Serial.println("[wdt] couldn't subscribe loop() to the task watchdog");
    return;
  }
  g_on = true;
  Serial.printf("[wdt] watching loop() and both idle tasks, %u s\n", static_cast<unsigned>(kLoopWdtTimeoutMs / 1000));
}

void loop_wdt_feed() {
  if (g_on) esp_task_wdt_reset();
}
