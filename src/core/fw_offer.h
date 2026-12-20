// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// A firmware update offered by Homespeak (TaskTask/homespeak docs/plans/firmware-updates.md): the `fw.offer` message
// on the screen's link, checked before a byte is downloaded. The offer carries the release's signed manifest; the
// screen checks its Ed25519 signature against the release key built in here (Homespeak is trusted with the timing,
// not with what the image is), finds the image for its own board and variant in it, and keeps that image's sha256 and
// size to check the download against. Portable: host-tested in test/test_fw_offer.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

// The release key's public half: the same key as Homespeak's core/firmware.py RELEASE_KEY and scripts/fw_release.py.
extern const uint8_t kFwReleaseKey[32];

struct FwOffer {
  std::string id;        // the offer, echoed in fw.progress / fw.result
  std::string version;   // what the screen will say as fw once it runs it
  std::string path;      // /v1/firmware/<id>.bin on the link's own host and port
  uint32_t size = 0;
  uint8_t sha256[32] = {};
  // The release's CI run number (the manifest's `build`), signed with it. The screen refuses a
  // build at or below the last one it wrote, so an older signed release can't be replayed to downgrade it.
  uint32_t build = 0;
};

struct FwCheck {
  bool ok = false;
  std::string error;     // why it was refused (sent back in fw.result)
  FwOffer offer;
};

// `json` is the whole fw.offer message. `max_size` is the free OTA slot.
FwCheck fw_check_offer(std::string_view json, std::string_view my_board, std::string_view my_variant,
                       size_t max_size, const uint8_t key[32] = kFwReleaseKey);
// {"t":"fw.cancel","id":...}: the id, or "" when the message isn't one.
std::string fw_cancel_id(std::string_view json);

std::string fw_progress_json(const std::string& id, int pct);
std::string fw_result_json(const std::string& id, bool ok, const std::string& error = "");
// What this screen runs: its version, the OTA state (valid, pending, new, usb, unknown) and the version a rollback
// came back from, if it did. Sent when the link comes up and when the image is confirmed.
std::string fw_state_json(const std::string& fw, const std::string& ota, const std::string& rolled_back_from);

// The head of the image download's HTTP response (up to the blank line): true for a 200 whose Content-Length is
// `size`, with no Transfer-Encoding (the image comes as it is, in one piece).
bool fw_http_head_ok(std::string_view head, uint32_t size);

bool fw_base64_decode(std::string_view in, std::string* out);
bool fw_hex32(std::string_view hex, uint8_t out[32]);
