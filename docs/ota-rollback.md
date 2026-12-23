# OTA rollback

An over-the-air update that crashes, hangs or never gets back online puts the previous image back by itself. It
uses ESP-IDF's app rollback, which this firmware's bootloader and sdkconfig already have
(`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`, `CONFIG_APP_ROLLBACK_ENABLE=y`). No eFuse, anti-rollback, secure boot
or flash encryption is involved, and none should be turned on.

## Why it did not work before

Arduino-ESP32's `initArduino()` marks a fresh OTA image valid *before `setup()`* unless the sketch defines
`verifyRollbackLater()` returning true. This firmware did not, so every image was confirmed on its first boot,
the guard in `src/board/ota.cpp` never saw a pending image, and e84f0e4's crash loop on voice_dev (a reset every
2 s, before MQTT) kept going until a USB reflash. `src/board/ota.cpp` now defines it (`extern "C"`: the core's
weak default is a C symbol; `nm firmware.elf | grep verifyRollbackLater` shows `T`, not `W`).

## How it works

1. `/update` writes the image to the other OTA slot. Before `Update.end()` makes it bootable, it checks the
   image's board marker (`NSBOARD=<board>;`, `core/ota_guard.h`) and refuses (409) an image for another board, or
   one with no marker. `scripts/ota_upload.py` makes the same check before sending.
2. The uploading image notes the new image's version in NVS (`ota`/`trying`) and reboots. The bootloader boots
   the new image as *pending verify*. The new image logs `[ota] new image pending verification ...`, rewrites
   the note with its full version, and starts a 5-minute `esp_timer`. This is the first thing `setup()` does,
   before I2C, touch, the panel or Wi-Fi start, so a hang in any of them is still on the clock. It also covers setup
   mode, so an update that lost the settings rolls back too. (Until 2026-12-15 it was armed only after the panel
   and Wi-Fi had started: 921b7f2 on the lab wall CrowPanel sat dead after its OTA until a power cycle.)
3. It is confirmed (`esp_ota_mark_app_valid_cancel_rollback`) once it has been healthy for 60 s without a break
   (`OtaConfirmGate`). Healthy means MQTT connected, plus the voice link on a voice screen
   (`ota_image_healthy` in `core/panel_config.h`); a board without MQTT settings only needs Wi-Fi.
   Log: `[ota] image confirmed after 60 s healthy (ESP_OK)`.
4. Otherwise:
   - **Any reset before confirmation** (panic, watchdog, brownout, a crash loop, also a power cut or a
     restart from the settings page): on the next boot the bootloader finds the image still pending, marks it
     aborted and boots the previous slot.
   - **A hang:** the task watchdog (`board/loop_wdt.h`, armed right after the deadline) watches `loop()` and both
     cores' idle tasks with a 60 s timeout, so a stuck `loop()`, `setup()` or core resets the board, which then
     rolls back as above. It also resets a confirmed image that hangs. Before 2026-12-15 only core 0's idle task
     was watched (the IDF default), with nothing on `loop()`.
   - **Never healthy:** at 5 minutes the timer (it runs on the esp_timer task, so a stuck `loop()` does not stop
     it) logs `[ota] not healthy within 300 s, rolling back` and calls
     `esp_ota_mark_app_invalid_rollback_and_reboot()`.
5. The previous image reads the two otadata records (logged as `[ota] otadata seq .. state ..`). If the newest
   one failed (aborted by the bootloader, or invalid from the deadline) it is running as a rollback: it logs
   `[ota] ROLLED BACK: <failed version> failed to confirm, running <version> again` and reports it. The failed
   version comes from the NVS note, else from the failed slot's app description. This reads flash, not a one-shot
   note, so it holds on every boot until the next update. (Until 2026-12-14 it relied on the note alone, and
   Surface3's test on voice_dev saw a deadline rollback go unreported.)
6. While an image is on trial `/update` refuses another upload (409): writing over the other slot would destroy
   the last known good image.

A voice screen whose voice server is down during an update rolls a good image back. That costs nothing but a
retry.

## Boards whose bootloader has no rollback (app-level rollback)

An OTA never replaces the bootloader. A board first flashed before `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` (e.g.
nightstand_dev) boots a new image in state `NEW` and never marks it pending, so the steps above can't undo it: a
hang or crash loop there needs USB (nightstand_dev on 0c2f5be, 2026-12-15). On such a board the image rolls itself
back (`core/ota_guard.h` `app_trial_on_boot`, `board/ota.cpp`):

1. First thing in `setup()`, a `NEW` image counts its boot in NVS (`ota`/`tslot`, `tfw`, `tboots`: a different
   slot or version starts again at 1), logs `[ota] boot N of 3 on trial ...` and arms the same 5-minute deadline.
   A hang anywhere later trips the 60 s task watchdog, so a hang counts as a boot too.
2. Healthy for 60 s: `esp_ota_mark_app_valid_cancel_rollback()` marks the slot `VALID` (that only writes otadata,
   so it works with any bootloader) and the count is cleared.
3. A 4th boot without confirmation, or the deadline: `esp_ota_set_boot_partition()` on the other slot (it checks the
   image there first), NVS `ota`/`applrb` = the failed version, restart. This writes a newer otadata record, which
   every bootloader follows; marking the image `INVALID` alone may be ignored by an old one. If the other slot holds
   no valid image it logs that and keeps running.
4. The image it goes back to boots `NEW` too. If it has this code, it sees `applrb`, confirms itself at once (it ran
   before the update) and reports `rolled_back_from`. `applrb` is cleared by the next upload.

A crash before `setup()` (static initialisation, PSRAM start) is not counted. The boot report adds
`"app_rollback":true` (and `"trial_boots"` while counting), and every image with this carries the marker
`NSAPPROLLBACK=1;`. `scripts/ota_upload.py` refuses to send an image without it to a board whose bootloader can't
roll back: one whose `/info` says `ota` `new`, or one with no `/info` at all (`--first-update`: old firmware can't
say). `--no-rollback-ok` overrides. USB-flashing the bootloader once gives such a board the real rollback.

nightstand_dev turned out not to be one of these boards. Its first OTA with `/info` (d0995b7, 2026-12-22) read
`ota` `pending` during the trial and `bootloader` `v5.5.2-729-g87912cd291`, the same as the spare and the lab wall,
so its bootloader has real rollback. The 0c2f5be hang on 2026-12-15 was the sdkconfig drift with a halt on panic,
not a missing rollback. Images from before the board marker (such as `nightstand-3675729.bin`) can't be sent back by
OTA: `/update` and `ota_upload.py` both refuse an image with no `NSBOARD` marker. To go back over Wi-Fi, use a
marked build.

## Boot report

Retained on `tele/<panel>/boot`, logged as `[ota] boot report {...}`, and served without auth at `GET /info`:

```json
{"fw":"<git describe>","board":"sunton-4.3","reset":"panic","partition":"ota_0","ota":"valid",
 "rolled_back":true,"rolled_back_from":"<failed version>","bootloader":"v5.5.2"}
```

- `ota`: `pending` (on trial), `valid` (an OTA image, confirmed), `usb` (flashed over USB, nothing to confirm),
  `new` (the bootloader does not do rollback: on app-level trial, see above; flash that board's bootloader over USB
  once), or `unknown`.
- `reset`: `esp_reset_reason()`, the same as `reset=` in the startup event.
- `rolled_back`: the last update failed and this is the image before it. It stays true until the next update.
- `bootloader`: the IDF version in the bootloader's description, empty if it has none (an old bootloader).
- `/info` adds `uptime_s`, so `ota_upload.py --wait` can tell the restarted board from the one that took the
  upload. Firmware from before `/info` answers it 404; `--wait` reports that as "old firmware answering", apart
  from "no reply", and stops with exit status 2 if the old firmware comes back after a silence (the new image
  rolled back or never booted). On a timeout it says which of the two it saw last.

HA discovery adds three diagnostic sensors per panel: Firmware, Last restart and Firmware update, each with the
whole report as attributes.

### Restarts that read `reset wdt`

On voice_dev the restart after an upload often showed `rst:0x10 (RTCWDT_RTC_RST)` and `reset wdt` instead of
`software`. `esp_restart()` arms the RTC watchdog (1 s system reset, then 2 s RTC reset) before it resets the CPU,
so an RTC reset means that restart path stalled and the watchdog finished the job. It never affected rollback: the
bootloader's choice depends only on otadata, which is written before the restart. The only effect was the label.

Surface3's capture (2026-12-14, a893733) showed what was running when it hung. `[ota] end ok` was followed 1 s
later by `[net] wifi down` (esp_restart's Wi-Fi shutdown handler), then the voice link's `ssl_client
data_to_read -76` and `NetworkClientSecure closing connection`, then the ROM banner with rst:0x10. Another
restart went the same way up to the TLS close and ended in a normal rst:0xc. So the voice task was closing its TLS
session on core 0 while esp_restart() reset and stalled that core. Its buffers and Wi-Fi's are in PSRAM, so the
reset could catch it mid-access and wedge the cache. The restarts the firmware makes on purpose (after an upload,
at the rollback deadline, after saving settings) now call `voice_stop_for_restart()` first. It has the voice task
close TLS while Wi-Fi is still up and park, waiting up to 1.5 s and logging `[voice] link closed for restart`.
This is a mitigation, not proven yet: watch the `rst:` line after the next uploads. A restart from a panic or a
watchdog cannot do this.

It wasn't enough: on 2026-12-15 f8d0fe4's restart after uploading 7829547 to voice_dev again ended in rst:0x10. Since
then every deliberate restart goes through `system_restart(why)` (`board/restart.h`). It closes the voice link. It
also leaves `why` in NVS (`sys`/`restart`). The next boot reports the restart
under that name (`reset` `ota`, `settings`, `settings wiped`, `rollback`, `app-level rollback`, `offline`), with the
hardware's reason in `reset_hw` when it wasn't a plain software reset (`wdt`: that restart still stalled). A note left
before a reset that turns out to be something else (panic, power-on) is dropped. The label only appears when the
image that restarted has this code: the first update from older firmware still reads `wdt` or `software`.

6334f16's version also turned Wi-Fi fully off (`WiFi.mode(WIFI_OFF)`: stop, deinit, PHY off) and waited 200 ms
before `esp_restart()`. That made it worse: on voice_dev both restarts that took that path ended in rst:0x10, and
the one restart made by the older plain `esp_restart()` that day ended in rst:0xc. Now Wi-Fi is again left to
`esp_restart()`'s shutdown handler, and the final `esp_restart()` runs from a top-priority task pinned to core 0.
On the S3, `esp_restart_noos()` then resets and stalls core 1 and resets both cores together, instead of resetting and
unstalling core 0 from core 1. Every step logs a line with its time, core and task (`[sys] restart <ms> ms core <n>
task <name>: <step>`). The last line, `[sys] restart: shutdown handlers done`, is printed by a handler registered
at boot, after Wi-Fi's own handler has run. A capture that ends in rst:0x10 shows how far the restart got. The
`[boot]` line gives the same reason as the boot report, plus `hw <reason>` when that differs.

## Updates from Homespeak

Homespeak can update a screen over its voice link (TaskTask/homespeak `docs/plans/firmware-updates.md`), with
Ryan's approval each time, one device at a time. It never does so during a voice turn or the doorbell. The image is
checked as tightly as an upload, and the same rollback guard follows:

1. Homespeak sends `fw.offer` with the release's manifest and its Ed25519 signature. `core/fw_offer.cpp` checks
   the signature against the release key built into the firmware (`kFwReleaseKey`; Monocypher,
   `src/core/monocypher`), so Homespeak decides when an update happens, never what the image is. It then finds the
   image for this board and variant in the manifest and requires the offer's version, size and sha256 to be that
   image's.
2. The screen refuses an offer whose release build (the manifest's CI run number) is at or below its floor: the
   highest build it has written from an offer (NVS, raised before `Update.end()`), or its own image's CI run
   (`NS_FIRMWARE_BUILD`, from `scripts/git_version.py`), whichever is higher. If NVS can't be read it refuses. That way an older signed release can't be replayed to downgrade it, and a release
   that rolled back isn't offered again. It also refuses when the running image isn't confirmed yet, during an upload, during a voice turn or on the
   doorbell page, or when the link isn't pinned `wss://`. Otherwise it downloads `/v1/firmware/<offer>.bin` from the
   link's own address and port, with the pinned certificate as the only trust anchor and its own token. Homespeak
   serves the file only to the device the offer went to, only over TLS, and only while the offer stands.
3. The download task (PSRAM stack) passes 4 KB chunks to the loop task, which writes them (a task whose stack is
   in PSRAM must not write flash). Before `Update.end()` the loop task checks the board marker and the sha256 from
   the signed manifest. A voice turn, the doorbell, `fw.cancel` or the link going down stops it, and the slot is
   left unbootable.
4. `fw.result ok`, then a restart into the new image: pending-verify and the 60 s / 5 min guard above (or the
   app-level trial). The screen sends `fw.state` (`fw`, `ota`, `rolled_back_from`) when the link comes up and
   when the image is confirmed. That tells Homespeak whether the update stuck or rolled back.

`tools/fw_offer_fixture.py` writes the signed test fixture for `test/test_fw_offer`. Its key is a test key, not
the release key.

## Room for two images

| Board (env) | Flash | OTA slots | Image |
|---|---|---|---|
| Sunton 4.3" (`nightstand`), incl. the voice screens | 16 MB | 2 × 6.25 MB | 3.32 MB (51 %) |
| Waveshare 7B (`nightstand-7b`) | 16 MB | 2 × 6.25 MB | 3.24 MB (50 %) |
| CrowPanel 7.0 (`crowpanel-7`, lab wall) | 4 MB | 2 × 1.94 MB | 1.97 MB of the 2.03 MB the build allows (96.9 %; `-p2only` 97.7 %) |

Sizes as of the Homespeak updates (2026-12-20). The CrowPanel is the tight one. An image that outgrows its slot cannot be sent over the air at all.

## Testing on a spare screen

Two deliberately bad 4.3" builds exist for this. Never install them on a screen in use:

- `pio run -e nightstand-test-panic` aborts 2 s into `loop()` on every boot.
- `pio run -e nightstand-test-never-healthy` runs normally but never counts as healthy.

Procedure, on a screen with USB attached so a failure costs nothing:

1. USB-flash the good build: `pio run -e nightstand -t upload`. A USB flash boots as valid (not on trial).
2. OTA the good build again (`scripts/ota_upload.py --wait ...`). This checks the confirm path: pending, then
   `[ota] image confirmed after 60 s healthy`.
3. OTA `.pio/build/nightstand-test-panic/firmware.bin`. Expect `[ota] new image pending verification`, then
   `[ota] TEST BUILD: panicking on purpose` and a panic. The next boot runs the good version again with
   `reset panic` and `[ota] ROLLED BACK: ...`, and the boot report has `"rolled_back":true`.
4. Optional: OTA `nightstand-test-never-healthy`. It rolls back at 5 minutes with `reset software`.
