# Voice assistant: design

Status: phase 0 built (2026-12-11); see "Phase 0 status" under the build plan. The server is
[rgregg/nightstand-voice](https://github.com/rgregg/nightstand-voice); its `docs/protocol.md` is the exact wire
protocol and wins where this document and it differ. The hardware is in [voice-plinth.md](voice-plinth.md); the
screen firmware it sits beside is in [design.md](design.md).

## Intent

Ryan's nightstand gets a voice assistant you can talk to from bed. Only one nightstand has voice; the other keeps
its screen as it is. (The server and protocol still handle more than one satellite, so a second could be added
later without changes.) Say the wake word, or tap the screen, then ask:
turn things on and off, ask how warm it is, set a timer, ask a question, or say "play ocean noise" and go to sleep
to it. The screen beside it shows that it is listening, what it heard, the answer, the timers and whether the mics
are muted.

It is built from three parts we write ourselves:

1. **Voice firmware** on the XIAO ESP32-S3 in the voice plinth (this repo, same style as the screen firmware).
2. **A voice server**: one container on Komodo, one config file (new repo, proposed name `rgregg/nightstand-voice`).
3. **A voice overlay in the screen firmware** (this repo), which talks to the same server.

Home Assistant is used only to read and control devices. There is no Assist pipeline, no ESPHome and no OpenClaw.

## Goals

- Feels seamless for the whole family: fast, forgiving of how people phrase things, and predictable.
- Two interchangeable "brains" behind one tool layer, swapped with one line of config:
  - **Realtime:** a speech-to-speech model (Gemini Live, GPT Live, ElevenLabs realtime, all through OpenRouter's
    Realtime API), continuous two-way audio, barge-in.
  - **Chain:** speech-to-text, then Claude with tools, then ElevenLabs text-to-speech.
- Tools: Home Assistant control and state, web search, timers, the sleep-sound player, and general answers from
  the model itself. Adding a tool (weather, calendar, shopping list) is one Python file.
- Voice sees only the entities listed in a YAML file in git.
- Every exchange is logged, and a replayable eval set scores any change to a prompt, model or the entity file.
- Sleep sounds (ocean first, then rain, fan and others) play all night from the device itself and keep playing if
  the server, Wi-Fi or internet drops. Ocean, the default, always works offline.
- Privacy: no audio leaves the device before the wake word (or a tap). The mute switch cuts the mics in firmware.

## Non-goals (v1)

- Knowing *who* is speaking (speaker ID). Everyone gets the same assistant. See open question 11.
- Wake-word-free offline commands. Without the server, the only voice features are the ones on the device
  (ocean noise keeps playing, timers already set still ring). See Failure modes.
- Music or podcast playback *on the bedside speaker as its main job*. It is a 3 W speaker, not a hi-fi. Music
  itself is no longer a non-goal (2026-12-30): voice plays music on the Home Assistant or Music Assistant speakers
  listed by name in `entities.yaml` ("play Norah Jones on the kitchen speaker"), and on a Homespeak device that says it can play music
  ([homespeak #11](https://github.com/TaskTask/homespeak/issues/11), homespeak `src/homespeak/voice/tools/music.py`,
  `docs/plans/2026-12-22-music-on-every-device.md`). Music and the sleep sound replace each other on a device.
- Any change to the NSPanel Lovelace UI add-on. The screen's pages still come from it, unchanged.
- Signed firmware, secure boot, flash encryption (same scope as the screen; see Security).

## Anti-goals

These would make it a failure even if it technically works:

- **Audio leaving the bedroom without a wake word or a tap.** Not "rarely": never, by design.
- **Lighting up a dark bedroom.** A voice turn at night shows on the screen at its readable floor, not full
  brightness (the screen's existing rule).
- **A sleep sound stopping in the night** because Wi-Fi blinked, the server restarted or an update landed.
- **Both nightstands answering at once.** One wake word, one answer.
- **Voice acting on something nobody listed.** An entity missing from the entity file does not exist for voice.
- **Changes nobody can measure.** A new model or prompt goes in only after the eval set has run against it.

## Architecture

```mermaid
flowchart LR
  subgraph Plinth["Voice plinth (Ryan's nightstand)"]
    MICS["2 mics"] --> XMOS["XMOS XU316<br/>AEC, noise suppression<br/>(Seeed I2S firmware)"]
    XMOS -- "I2S: processed mic audio" --> XIAO["XIAO ESP32-S3<br/>voice firmware<br/>wake word, mixer, sleep sounds"]
    XIAO -- "I2S: playback<br/>(also the AEC reference)" --> XMOS
    XMOS --> AMP["codec + class-D amp"] --> SPK["4 Ω speaker"]
    MUTE["rear mute switch<br/>GPIO4"] --> XIAO
  end
  subgraph Screen["Screen (Ryan's nightstand)"]
    SCR["Sunton ESP32-S3<br/>screen firmware"]
  end
  subgraph Komodo["Komodo host (LAN)"]
    VS["voice server<br/>(one container)"]
    LOG[("turn log<br/>SQLite + audio")]
    VS --- LOG
  end
  XIAO <-- "WebSocket: PCM audio + JSON<br/>full duplex" --> VS
  SCR <-- "WebSocket: JSON state + taps" --> VS
  SCR <-- "MQTT (unchanged)" --> ADDON["NSPanel Lovelace UI add-on"] --- HA
  VS <-- "WebSocket API<br/>(states, registry, services)" --> HA["Home Assistant"]
  VS <-- "HTTPS / WSS" --> CLOUD["OpenRouter (all models)<br/>ElevenLabs (chain STT/TTS)"]
```

The XIAO and the screen are separate Wi-Fi clients. There is no wire between them besides power. Each one holds
its own WebSocket to the voice server, and the server ties a satellite to its screen by name in its config.

### Who does what

| Component | Responsibilities | Does not |
|---|---|---|
| XMOS XU316 (Seeed I2S firmware, flashed once) | Echo cancellation against the XIAO's playback, noise suppression, gain control, two processed mic channels out over I2S; drives the codec and amp | Decide anything. It has no network. |
| XIAO voice firmware | Wake word; mute switch; the audio stream to and from the server; mixing TTS, sleep sounds and chimes, with volume, fades and ducking; sleep sounds and chimes in flash (and fetched sounds in PSRAM); timers it was told about (rings them even offline); OTA | Speech recognition, understanding, HA calls |
| Voice server | Device sessions; picking one satellite if more than one hears the wake word; the brains; the tool layer; HA client; timers (source of truth); the turn log; serving the screen's state feed | Store audio from before a wake word (it never gets any) |
| Screen firmware (new overlay) | Show listening state, level meter, what it heard, the answer, timers, mute, sleep-sound state; tap to talk; sleep-sound controls | Hear anything. The screen has no mic. |
| Home Assistant | Device state and control, through its WebSocket API with a long-lived token | Any voice processing |
| Eval harness (in the server repo) | Replay recorded and synthetic utterances through any brain, score pass/fail, compare runs | Touch real devices (it uses a fake HA) |

## The voice firmware (XIAO)

Same repo, same style as the screen: PlatformIO, the pioarduino platform the screen already uses, Arduino framework
with ESP-IDF components, C++17, a portable `src/core/` unit-tested natively, and a thin board layer.

### Layout in the repo

- `platformio.ini` gets a third environment, `voice` (board `seeed_xiao_esp32s3`). The `nightstand` env's
  `build_src_filter` changes from `+<*>` to `+<*> -<voice/>`, and `voice` builds `+<core/> +<voice/>`.
- `src/voice/`: `main.cpp`, `audio_in`, `audio_out` (mixer), `wakeword`, `link` (WebSocket client), `mute`,
  `sounds` (flash partition reader), `timers`, `ota`.
- Portable logic goes in `src/core/` with native tests, as now: the voice message parser and builder, the mixer
  maths (fades, ducking, volume curve), the satellite state machine, timer bookkeeping, the ADPCM decoder, the
  reconnect backoff.
- The screen's board code (`src/board/ota.*`, `config_store.*`) is reused where it fits. The SoftAP portal is not:
  the plinth has no screen to show the portal's passphrase on (see Provisioning).

### Tasks

| Task | Core | Does |
|---|---|---|
| `audio_in` | 1 | Reads I2S from the XMOS, splits the two channels, downsamples 48→16 kHz, writes 20 ms frames to a ring buffer. Zeroes everything while muted. |
| `wakeword` | 1 | Runs microWakeWord on the wake-word channel. Keeps a 500 ms pre-roll of the speech channel in RAM. |
| `link` | 0 | Wi-Fi and the WebSocket. Sends mic frames only while a turn is open. Receives speaker audio into a jitter buffer. |
| `audio_out` | 1 | Mixes TTS + sleep sound + chimes, applies volume, fades and ducking, writes I2S to the XMOS. |
| main loop | 0 | Mute switch, timers, NVS, OTA HTTP endpoint, logging. Never blocks on the network (same rule as the screen). |

Wi-Fi power save is off (`WIFI_PS_NONE`): the plinth is on mains, and modem sleep adds up to ~100 ms of latency to
every packet.

### XMOS firmware choice

Seeed's ReSpeaker Lite repo lists these XMOS images: USB v2.0.7, I2S v1.0.9, I2S "micro wake word" v1.1.0, and 48
kHz versions of both I2S images. The "micro wake word" image processes the two channels differently: channel 0 is
tuned for speech recognition and channel 1 for microWakeWord. The community ESPHome configs (formatBCE) ship the
48 kHz v1.1.0 image.

**Decision (pending a bench check): the 48 kHz "micro wake word" I2S image, v1.1.0.** Channel 1 feeds the wake
word, channel 0 feeds the server. 48 kHz also lets the ocean noise and TTS play above 8 kHz, which the 16 kHz image
cannot. The XIAO downsamples mic audio to 16 kHz (cheap) and upsamples playback.

Flash it over USB with Seeed's DFU tool before the XIAO goes on, while the board is still a USB device (Ryan has
the USB version; the I2S image turns that off). Later updates can go over I2C from the XIAO (the I2S firmware has
a DFU service at address 0x42), but that is not in v1.

Before flashing, use the board as a USB mic on a laptop for phase 0 (see Build plan).

### Echo cancellation and its open risk

The XMOS cancels the echo of what the XIAO plays, using the XIAO's I2S playback stream as its reference. So every
sound the device makes (TTS, ocean noise, chimes) must go out through the XMOS, never around it. It does, by
construction: the XMOS drives the codec and amp; the XIAO has no other audio path.

**Risk:** a GitHub issue opened 2026-12-02 on Seeed's XMOS firmware repo
([sln_voice_respeaker_lite#2](https://github.com/respeaker/sln_voice_respeaker_lite/issues/2)) reports that on a
ReSpeaker Lite with a XIAO, a synthetic echo cancels but real echo from the JST speaker does not (median ~2 dB of
reduction), with the mic echo arriving ~13 ms before the reference. It uses a modified build, has no reply yet, and
may not apply to the stock image. It matters a lot here: wake word over ocean noise, and barge-in over TTS, both
need working AEC.

**Decision:** the first bench test when the XIAO arrives is an AEC test (play the ocean loop at night volume and
at full volume, record channel 0 and 1 with and without playback, measure the drop). The design has fallbacks
either way:
- Ducking (below) lowers the ocean and TTS the moment a turn starts, so the *command* after the wake word is
  heard cleanly even with weak AEC.
- The wake word itself must be heard over the ocean noise. Ocean noise is steady broadband noise, which the XMOS
  noise suppressor handles even without AEC; the eval set includes wake words over ocean noise to measure it.
- Barge-in over TTS needs AEC. If AEC is weak, the realtime brain runs with barge-in off and the screen's tap
  still interrupts.

### Wake word

| | microWakeWord | ESP-SR WakeNet |
|---|---|---|
| Runtime | TensorFlow Lite Micro (Espressif's `esp-tflite-micro` component) plus the `esp-micro-speech-features` front end | Espressif's `esp-sr` component (WakeNet9 / 9s / 10) |
| Ready models | `okay_nabu`, `hey_jarvis`, `hey_mycroft`, `alexa` and others (esphome/micro-wake-word-models) | Espressif's list ("Hi ESP", "Alexa", "Hi Lexin" and more) |
| Custom wake word | Open training pipeline (`ohf-voice/micro-wake-word`), trained on synthetic TTS samples, on our own PC | Espressif's customisation service, or its TTS training pipeline; not self-serve on our PC |
| XMOS support | The v1.1.0 image has a channel tuned for it | None special |
| Outside ESPHome | No ready library: we port ESPHome's component (front end + streaming model + sliding-window detection) | Library ready to call |
| Licence | Apache 2.0 | Free, Espressif chips only |

**Decision: microWakeWord.** The XMOS image is tuned for it, custom words can be trained at home, and HA Voice PE
and the ReSpeaker community use it on this same hardware. The cost is a port of ESPHome's `micro_wake_word`
component into `src/voice/wakeword` (a few hundred lines). Start with a stock model (`hey_jarvis` or `okay_nabu`),
train a custom phrase later (open question 2). Detection runs on 16 kHz audio in 10 ms steps and costs a modest
slice of one core plus ~100–300 kB of model and arena.

Not verified: an Arduino build of `esp-tflite-micro` under pioarduino's hybrid compile. If it fights, the voice env
switches to `framework = espidf` (the board code is small).

### Mute switch

GPIO4 (D3), internal pull-up, switch to GND. **High = muted**, so a broken wire reads as muted.

- Read in the main loop with 50 ms debounce, and at boot before `audio_in` starts.
- While muted, `audio_in` writes zeros into the ring buffer, the wake word is stopped, any open turn is closed
  (`turn_end{reason:"muted"}`), and `link` refuses to send mic frames. The XMOS keeps running (it still drives the
  speaker), so ocean noise, timers and announcements keep playing.
- The cut is in firmware: the switch is wired only to the XIAO, and the mic audio reaches the network only through
  the XIAO. There is no verified I2C command to mute the XMOS mics, so we do not claim a hardware cut.
- The XIAO sends `mute{state}` to the server at once and on every reconnect; the server forwards it to the screen,
  which shows a crossed-out mic on every page.

### Provisioning

The plinth has no screen. First setup is over USB: `scripts/provision_voice.py` writes the Wi-Fi SSID and
password, the server URL, the device name and its device token into NVS over the serial port. Never on the command
line (same rule as `ota_upload.py`): from a file, or from the environment. Do it before the board goes into the plinth: the
plinth has no opening for the XIAO's USB-C ([parts-family.md](parts-family.md#enclosure-design-rules)), so later USB
work means the base off and the board out.

### OTA

Same as the screen: an HTTP `/update` endpoint with digest auth (admin password in NVS), uploaded with
`scripts/ota_upload.py`, and rollback if the new image does not reach the voice server within 3 minutes. An update
never starts while a sleep sound is playing (the endpoint answers 409 busy); the uploader says so.

The sounds partition (the pinned default sound, chimes, stored phrases) updates separately through `/sounds`, so a
new ocean loop doesn't need a firmware build. Other sounds arrive by fetch (see Sleep sounds).

Remember the plinth note: unplug the rear supply before plugging a computer into the XIAO.

### Flash budget (8 MB)

The plain XIAO ESP32-S3 has 8 MB flash and 8 MB PSRAM.

| Partition | Size |
|---|---|
| bootloader, partition table, NVS, otadata, coredump | ~0.2 MB |
| app slot 0 | 2.5 MB |
| app slot 1 | 2.5 MB |
| `sounds` (data partition): clips, the pinned default sound, one cache slot | 2.75 MB |
| **total** | **~7.95 MB** |

The app (Wi-Fi, WebSocket, TFLite Micro, models, HTTP server) should fit in ~1.6 MB; 2.5 MB leaves room.

## Sleep sounds

Every night someone says "play ocean noise". It has to just work, all night. Ocean is the first of a small library
of named sleep sounds (rain, fan, brown noise and so on can be added later); ocean stays the default and always
works offline.

### Where a sound comes from

| Option | Size | Quality | Notes |
|---|---|---|---|
| Stream from the server while playing | 0 | Best | Stops when Wi-Fi blinks. Fails the main requirement, so never used. |
| Generated on the device (shaped noise, optional slow swell) | 0 | Exact for white/pink/brown noise; "synthetic surf" for ocean | No loop seam, never repeats. |
| Raw PCM loop in flash, 16 kHz | 1.9 MB/min | Good to 8 kHz | Only ~1 min fits. |
| **IMA ADPCM loop, 24 kHz mono** | **0.72 MB/min** | **Good to 12 kHz; ADPCM hiss is hidden by the noise itself** | **Decoder is ~100 lines, no library.** |
| Opus loop, 32 kbit/s | 0.24 MB/min | Best per byte | Needs an Opus decoder on the XIAO (CPU, code size). Not worth it yet. |

**Decision:** two kinds of sound.

- **Loops:** a recording made into a seamless loop, IMA ADPCM at 24 kHz mono. Ocean is one.
- **Generated:** a recipe the firmware plays with no stored audio: `white`, `pink` and `brown` noise, each with a
  tone filter, and `surf` (pink noise with a slow, irregular swell). They cost nothing in flash and can't run out.

Once a sound starts, playback depends on nothing but the XIAO and the XMOS. Wi-Fi, the server and the internet can
all go away and it keeps playing until stopped, the sleep timer ends, or power is lost. After a power cut it does
**not** resume (a device that starts making noise by itself at 3 am is worse); open question 13.

### The sound library

The library is defined on the server in `sounds.yaml` (server repo), next to the source audio:

```yaml
default: ocean

sounds:
  ocean:
    names: [ocean, ocean noise, ocean sounds, the waves, waves, the sea, white noise]
    display: Ocean
    icon: mdi:waves
    kind: loop
    source: sounds/ocean_source.flac     # the recording the loop is made from
    loop_seconds: 120
    pinned: true                         # always in the device's flash
    fallback: surf                       # if the flash copy is missing or corrupt
  rain:
    names: [rain, rain sounds, rainfall]
    display: Rain
    icon: mdi:weather-pouring
    kind: loop
    source: sounds/rain_source.flac
    loop_seconds: 75
  fan:
    names: [fan, fan noise, the fan]
    display: Fan
    icon: mdi:fan
    kind: generated
    recipe: { noise: brown, lowpass_hz: 1800, hum_hz: 0 }
  brown noise:
    names: [brown noise, static]
    display: Brown noise
    icon: mdi:sine-wave
    kind: generated
    recipe: { noise: brown }
```

**Adding a sound.** Put a recording (WAV or FLAC, any rate) in `sounds/`, add an entry, and run
`voice-sounds build`. It cuts the loop (picks a section of `loop_seconds` with no gulls, voices or clicks that you
can override with `start:`), crossfades the tail into the head (2 s, equal power), high-passes it (see Speaker
suitability), normalises it to −18 LUFS so switching sounds doesn't jump in volume, and encodes it as a `.nsnd`
file. A generated sound needs only its entry. `voice-sounds play rain` previews it on the laptop.

**The `.nsnd` file:** a 64-byte header (magic `NSND`, format version, sample rate, codec = IMA ADPCM, sample count,
CRC32 of the data, id), then the ADPCM blocks. The loop point is the end of the file; the crossfade is baked in.
Names, icons and display names are not in the file: they live in the catalog, which the server sends to the device
and screen.

### Storage on the device

The `sounds` partition (2.75 MB, see Flash budget) is a small slot store with an index at the front:

| Slot | Size | Holds |
|---|---|---|
| index | 4 kB | id, hash, size, last played, pinned, per slot |
| clips | 0.2 MB | chimes, the wake tick, "I can't reach the server" and similar stored phrases |
| pinned | 1.45 MB | the default sound (ocean, 2 min at 24 kHz = 1.44 MB) |
| cache | 1.1 MB | one more loop sound, up to ~90 s at 24 kHz (rain, a stream); replaced least-recently-played |

**Budget per loop sound:** at most 1.1 MB to fit the cache slot, which is ~90 s at 24 kHz. That's enough for
steady sounds like rain or a stream (they loop well at 45–75 s). Ocean gets the bigger pinned slot because waves have
structure and a short loop is noticed. Generated sounds cost nothing, so as many as wanted.

If the family ends up with several favourite loops, there are two ways to grow (open question 15): shrink app slots
(the app should need ~1.6 MB of its 2.5) to make a second cache slot, or drop cached loops to 16 kHz (0.48 MB/min).

### Fetching a sound the device doesn't have

The server knows which sounds each device holds (from `hello`). When someone asks for one it doesn't have:

1. The server sends `sound.fetch{id, url, size, hash}`. The device downloads the `.nsnd` over HTTP from the server
   **into PSRAM** (1 MB takes about a second on the LAN), checks the hash, and only then starts playing (with the
   usual fade in). The reply ("playing rain") covers the wait.
2. While it plays from PSRAM, it writes the file into the cache slot in the background, replacing whatever was
   there. Next time it plays from flash, even offline.
3. Playback runs from PSRAM until stopped, so a Wi-Fi drop a minute after starting doesn't matter.

If the server is down, the device can still play: the pinned sound (ocean), whatever is in the cache slot, and every
generated sound. The screen marks the others as needing the server.

The pinned slot is written by `/sounds` OTA (or when `sounds.yaml` changes the default sound's file); the device
never evicts it.

### Choosing a sound

| | Voice | Screen |
|---|---|---|
| Start the default | "play ocean noise", "play sleep sounds", "play white noise" (open question 16) | Tap the sound tile on the home page |
| Start a named one | "play rain", "can you put the fan on" | Long-press the tile: a list of sounds, the current one ticked, ones that need the server greyed out when it's down |
| Stop | "stop", "stop the rain", "turn off the noise" | Tap the tile |
| Louder / quieter | "louder", "turn it down", "volume 3" | Slider in the same popup |
| Sleep timer | "play rain for an hour" | 30 / 60 / 90 min / all night in the popup |
| Switch | "play the ocean instead" | Pick another in the list: a 2 s crossfade, volume kept |

- **Names:** the server matches the spoken name against every sound's `names`, the same way as entity names.
  "Sleep sounds", "something to sleep to" or an unmatched "noise" plays the last one used on that device, else the
  default. Note "the fan" is ambiguous with a real fan entity; the entity file wins when a fan is exposed in that
  room, and the model asks if both could fit ("the fan sound or the ceiling fan?").
- **Volume:** 0–10, about 3 dB a step (0 = off). Remembered per device in NVS, shared by all sounds (they're all
  normalised to the same loudness). Default on first use: 3. Capped at 8 for all-night play.
- **Fades:** 8 s fade in on start (no sudden noise in a quiet room), 3 s fade out on "stop", 60 s fade out when the
  sleep timer ends.
- **Ducking:** when a turn starts (wake word or tap), the sound drops 18 dB within 150 ms. It comes back over 2 s,
  1 s after the reply ends. Ducking, not pausing: silence is more jarring than a dip when someone is half asleep.
- **Timers and chimes** play over the sound, which ducks for them too.
- **Mute** doesn't stop the sound (mute is about the mics).
- **"Stop"** while a sound plays and nothing else is going on means stop the sound. While a reply is speaking it
  means stop the reply.

The tool layer has `play_sound` (its `sound` argument is an enum built from the catalog), `stop_sound` and
`set_sound_volume`, so any brain can drive it. The server sends the device `sound.*` messages; the device owns
the actual playing state and reports it back, so the screen always shows what is really playing.

### Speaker suitability

The speaker is a 44.6 × 49.6 × 22 mm enclosed 4 Ω driver, driven at about 3 W from a 5 V class-D amp, firing down
into a 5 mm gap over the nightstand top.

- **Low frequencies:** a box that size has little output below ~200 Hz (not measured; typical for its size). Real
  surf has a lot of energy at 30–150 Hz. Fed to this speaker, that energy produces little sound but a lot of cone
  movement and, near full volume, distortion and buzzing. **Decision:** high-pass the loop at 150 Hz (2nd order)
  when it is made, plus a gentle shelf so it doesn't sound thin. The generated surf is shaped the same way.
- **Down-firing:** the desk under it acts as a boundary and adds some low-mid warmth, but a hollow or resonant
  nightstand can boom or rattle. The TPU feet decouple it. Check it on the real nightstand at night volume.
- **Quiet volumes:** night volume is probably 30–40 dB below full scale. Scaling the samples that far in software
  throws away resolution and makes any hiss louder relative to the sound. **Decision:** do the big steps with the
  codec's analog/output gain (the TLV320AIC3204 is on the XMOS's I2C bus; whether the XIAO can safely set it is to
  check on the bench) and the fine steps and fades digitally at 32 bits. If only digital volume is possible, keep
  the mix at 24 bits through to the XMOS. The XMOS's `AUDIO_PA_EN` control turns the amp off when nothing is
  playing, so there is no idle hiss in a silent room.
- **Fatigue:** 3 W is far above what anyone wants at night, so there is plenty of headroom. Cap sleep sounds at volume
  8 so the 4 Ω driver isn't run hard all night.

## The voice server

### Shape

- **Language:** Python 3.12, asyncio. Audio glue (resampling, VAD, WAV) is easy there.
- **Model access: OpenRouter only.** Every model goes through one OpenRouter key (`openrouter-nightstand-voice`,
  $25 limit): Claude and the other text models through chat completions, and the realtime brains through
  OpenRouter's Realtime WebSocket API (`wss://openrouter.ai/api/alpha/realtime`, the OpenAI Realtime event
  protocol). There is no direct OpenAI, Google or Anthropic key. The realtime adapter keeps its base URL and key
  configurable so a direct provider could be added later, but none is configured. ElevenLabs stays for the chain's
  STT and TTS: OpenRouter's audio endpoints only do batch transcription, with no streaming partials or end-of-speech
  detection.
- **Alpha risk.** OpenRouter's Realtime API is a public alpha: events, models and limits may change without notice,
  and on 2026-12-11 it answered `403 Realtime is not available for this account` until access is enabled for the
  account. OpenRouter's model pages also say Gemini 3.8 Live and GPT Live 1 don't accept tools, which would rule
  them out as brains here (unverified until access works). The chain brain is the default and doesn't depend on it.
- **One container**, one process. It listens on one port for device and screen WebSockets plus a small read-only
  web page (recent turns, device status, eval reports).
- **One config file** (`voice.yaml`), which points at the entity file (`entities.yaml`). Both are in the repo.
  Secrets and hostnames come from the environment, never from these files.
- **State:** SQLite plus an audio folder on a mounted volume. Timers and each device's last sleep sound survive a restart. The `.nsnd`
  files built from `sounds.yaml` are served from here too.

### Components

```
server/
  devices/      WebSocket endpoint, per-device sessions, satellite↔screen pairing, wake arbitration
  brains/       Brain interface; chain.py; realtime.py (OpenAI Realtime protocol, via OpenRouter)
  speech/       STT and TTS adapters for the chain brain (ElevenLabs first)
  tools/        one file per tool; registry; per-provider schema adapters
  ha/           Home Assistant WebSocket client, entity file loader, resolver
  timers/       timer store and scheduler
  turnlog/      turn records, audio files, retention
  evals/        eval runner, fake HA, scorers, report
voice.yaml
entities.yaml
evals/          eval cases and their audio
```

### Config file

```yaml
# voice.yaml: no secrets, no hostnames. ${VAR} comes from the environment.
home_assistant:
  url: ${HA_URL}
  token_env: HA_TOKEN
  entities: entities.yaml

brain: chain-haiku          # which of the brains below answers

brains:
  chain-haiku:
    kind: chain
    stt: { vendor: elevenlabs, model: scribe_v3_live }
    llm: { vendor: openrouter, model: anthropic/claude-haiku-5.5, effort: low }
    tts: { vendor: elevenlabs, model: eleven_flash_v2_5, voice: <voice id> }
  chain-sonnet:
    kind: chain
    stt: { vendor: elevenlabs, model: scribe_v3_live }
    llm: { vendor: openrouter, model: anthropic/claude-sonnet-5.5, effort: low }
    tts: { vendor: elevenlabs, model: eleven_flash_v2_5, voice: <voice id> }
  gemini-live:               # OpenRouter Realtime API (alpha)
    kind: realtime
    vendor: openrouter
    model: google/gemini-3.8-live
  gpt-live:
    kind: realtime
    vendor: openrouter
    model: openai/gpt-live-1

prompt: prompts/system.md   # shared by every brain; its hash goes in every turn record

devices:
  voice-ryan: { room: bedroom, side: north, screen: nightstand-ryan }   # the one voice nightstand

turns:
  follow_up_seconds: 5
  max_turn_seconds: 20
  keep_audio_days: 14

timezone: ${TZ}
```

Comparing models is a config change: add a brain block, point `brain:` at it, or run the eval set against any
named brain without changing what the live devices use (`voice-eval run --brain gemini-live`).

### Brain interface

Both kinds of brain look the same to the rest of the server:

```python
class Brain(Protocol):
    name: str

    async def run_turn(self, turn: Turn) -> None:
        """Consume turn.audio_in until the user is done, use turn.tools, and push events
        and reply audio until the reply ends or turn.cancelled is set."""

@dataclass
class Turn:
    id: str
    device: DeviceContext            # room, side, screen, what's playing, local time
    audio_in: AsyncIterator[bytes]   # 16 kHz mono 16-bit PCM, 20 ms frames, starts with the pre-roll
    tools: ToolSet                   # the same tools for every brain
    history: list[Exchange]          # earlier exchanges in this conversation (follow-ups)
    emit: Callable[[TurnEvent], Awaitable[None]]
    cancelled: asyncio.Event         # barge-in, tap, mute, the other satellite won

# TurnEvent kinds: heard_partial, heard_final, end_of_speech, tool_call, tool_result,
# reply_text (deltas), reply_audio (PCM chunks), reply_done, error.
# Every event carries a monotonic timestamp; the turn log builds per-stage latency from them.
```

- **Realtime brain:** opens the vendor session when the turn starts (or keeps one warm), streams `audio_in` to it
  (resampled to what the vendor wants: OpenAI's default is 24 kHz PCM, Gemini Live takes 16 kHz in and gives
  24 kHz out), maps vendor function calls to `turn.tools`, and relays reply audio. Endpointing and barge-in use the
  vendor's server-side VAD. Its transcript of what it heard arrives late or not at all, so the turn log also runs a
  cheap STT on the turn's audio afterwards, for the record.
- **Chain brain:** streams `audio_in` to the STT (ElevenLabs Scribe v2 Realtime takes 16 kHz PCM over a
  WebSocket, with VAD-based commits), sends the final text to Claude with the tools (streaming, prompt caching on
  the system prompt and tool list), runs tools, and streams reply text into the TTS sentence by sentence
  (ElevenLabs' `stream-input` WebSocket, `eleven_flash_v2_5`, `pcm_16000` output). Barge-in: the device keeps
  streaming mic audio while the reply plays; a local VAD on the server (Silero) cancels the reply when someone
  speaks over it.

### Tools

A tool is a Python file with a name, a description, a JSON schema for its input, and an async handler. The registry
turns it into each vendor's format (Claude tools, OpenAI Realtime function tools, Gemini function declarations), so
a tool is written once.

| Tool | What it does |
|---|---|
| `ha_control` | `{target, action, value?}`: turn on/off, set brightness, colour temperature, open/close/position, set temperature or HVAC mode, run a scene or script. `target` is a spoken name; the server resolves it through the entity file (below). |
| `ha_state` | `{target}`: current state of one entity or a room ("is the window open", "how warm is it in here"). |
| `ha_list` | `{room?}`: what voice can see, by room, so the model can answer "what can you control?". |
| `web_search` | `{query}`: a short, sourced answer. One implementation for every brain: a Claude call with Anthropic's web search tool (`web_search_20260318`), told to answer in two sentences. |
| `set_timer` / `cancel_timer` / `list_timers` | Named or unnamed timers. The server owns them; devices and screens get a copy. |
| `play_sound` / `stop_sound` / `set_sound_volume` | Sleep sounds. `{sound?, minutes?, volume?}` (`sound` is an enum from the catalog; empty = last used or default), `{}`, `{level?, change?}`. |
| `get_time` | Local date and time, for "what time is it" and for date maths. |

Maths and general questions are answered by the model itself, no tool. Later tools (weather, calendar, shopping
list) are one file each; each says in its file which brains get it.

**Resolving spoken names.** The model never sees entity ids. `ha_control` gets "the lamp" or "my lamp" and the
server resolves it, in order: an exact alias in the speaker's room → an exact alias elsewhere → "my X" via the
device's side → a fuzzy match above a threshold. If it's still ambiguous, the tool answers with the candidates and
the model asks ("the left lamp or the right one?"). A target that resolves to nothing is an error the model reports;
it never guesses an entity.

**Safe mode** (replaces `confirm: true` for security devices, 2026-12-30; homespeak #12, `voice/ha/safety.py`).
Locks, garage doors, alarm panels and door openers are security devices. With safe mode on, voice can read their
state ("is the front door locked?", "is the garage open?") and move them only in the safe direction: lock a lock,
close a garage door. Unlock, open and disarm are refused, and so is anything that would do them indirectly ("let the
dog walker in", a scene that includes one; a script's steps can't be seen, so no script that unlocks or opens
anything is listed). The refusal is enforced in the tool layer (`ha_control`), on
the service about to be called, before any call to Home Assistant, whatever the model asks for. A "yes" after a
refusal changes nothing, and nor does a web result. The assistant says it can't do that from here, and the screen
shows the same. Safe mode is `safe_mode:` in `entities.yaml`, on when absent, and is changed only in that file,
never by voice. Each entity's class (`security: lock | garage | status | none`) says which direction is safe; it is
worked out from HA when not set. Who is speaking (speaker ID) is never an input to it. `confirm: true` remains for
other entities that should ask first.

### Home Assistant client

One WebSocket to HA with a long-lived access token. At start it reads the area, device and entity registries
(`config/area_registry/list`, `config/device_registry/list`, `config/entity_registry/list`) and the current
states, then subscribes to state changes for the exposed entities only. Calls go out as `call_service`. If HA drops,
the client reconnects with backoff and tools answer "I can't reach Home Assistant right now".

Bulk-including by area needs the registries: an entity's area is its own `area_id` or, if empty, its device's.

## Entity file

`entities.yaml`, in git next to `voice.yaml`. Anything not in it is invisible to voice. The file is grouped by room;
a room can pull in a whole HA area and then exclude things; each entity can have spoken names.

```yaml
version: 1

# Domains voice may ever touch. An area include only brings in these.
domains: [light, switch, cover, climate, fan, scene, script, sensor, binary_sensor]

rooms:
  bedroom:
    names: [bedroom, our room, in here]   # "in here" = the room the device is in
    include_area: bedroom                 # every allowed-domain entity in HA's "bedroom" area
    exclude:
      - "sensor.*_battery"
      - "sensor.*_signal_strength"
      - "*_child_lock"
      - switch.bedroom_plug_2
    entities:
      light.bedside_left:
        names: [left lamp, Ryan's lamp]
        mine: left                        # "my lamp" said at the left nightstand
      light.bedside_right:
        names: [right lamp]
        mine: right
      cover.bedroom_shade_main:
        names: [shade, main shade, blinds]
      climate.bedroom_ac:
        names: [AC, air conditioning, the air]
      sensor.bedroom_temperature:
        names: [temperature, how warm it is]
        read_only: true

  bathroom:
    names: [bathroom, ensuite]
    include_area: master_bathroom
    exclude: ["sensor.*"]
    entities:
      climate.bathroom_floor:
        names: [heated floor, bathroom floor, floor heat]

  downstairs:
    names: [downstairs, kitchen, living room]
    entities:                             # no include_area: only these
      light.kitchen_main: { names: [kitchen lights] }
      cover.garage_door:
        names: [garage, garage door]      # safe mode: status and close only, never open
      lock.front_door:
        names: [front door]               # safe mode: status and lock only, never unlock

groups:
  all bedroom lights: [light.bedside_left, light.bedside_right, light.bedroom_ceiling]
```

Rules:

- An `include_area` brings in only the listed `domains`; `exclude` takes glob patterns on entity ids.
- Listing an entity under `entities:` includes it even outside the area, and adds its names.
- An entity without names gets its HA friendly name as its only name.
- `read_only`: state yes, control no. `confirm`: control only after a spoken yes (not used for security devices:
  safe mode decides those).
- `safe_mode: true` (top level, the default): security devices answer status and move only in their safe direction
  (above). `security:` on an entity sets its class when HA's own can't tell.
- Locks, alarms, garage doors, gates and doors, scenes, scripts and media players are never brought in by an area
  include, only by name. A lock or an alarm can't be marked `security: none`.
- `voice-ents check` validates the file against live HA: unknown ids, names used twice in one room, areas that
  don't exist, and what each include actually brought in. `voice-ents show bedroom` prints exactly what voice
  sees. The check runs at server start; a bad file refuses to load (the server keeps the last good one).

## Device ↔ server protocol

One WebSocket per device, kept open all the time:
`ws://<server>/v1/device?name=voice-ryan`, with `Authorization: Bearer <device token>`.

- **Text frames** are JSON control messages: `{"t":"<type>", ...}`.
- **Binary frames** are audio: a 4-byte header, then PCM.
  - byte 0: kind (`0x01` mic → server, `0x02` speaker → device)
  - byte 1: turn number (low 8 bits), so frames from a cancelled turn are dropped
  - bytes 2–3: sequence number (little-endian, wraps)
  - then 16 kHz, mono, signed 16-bit little-endian PCM, 20 ms (640 bytes) per frame.

Raw PCM is 256 kbit/s each way during a turn: nothing on a home LAN, and no codec to debug. Opus can come later if
it is ever needed.

### Satellite messages

| Direction | Message | When |
|---|---|---|
| dev → srv | `hello{fw, name, caps:{wake_words, sounds:[{id, hash}], generated:[...]}, mute, sound:{playing, volume, ends_at}, timers_hash}` | On connect |
| srv → dev | `welcome{server_time, config:{follow_up_s, duck_db, ...}, timers:[...]}` | Reply to hello |
| dev → srv | `wake{word, score, at}` | Wake word heard. No audio has been sent yet. |
| srv → dev | `turn_start{turn}` / `turn_reject{reason}` | This device won (or lost) arbitration. On start the device sends its pre-roll, then live mic frames. |
| dev → srv | binary mic frames | Only between `turn_start` and `turn_end` |
| srv → dev | `listening{}`, `thinking{}`, `speaking{}` | State changes, for the chime and the screen |
| srv → dev | binary speaker frames | The reply |
| srv → dev | `reply_end{follow_up_s}` | Reply finished; keep listening this long for a follow-up |
| srv → dev | `stop_playback{turn}` | Barge-in: flush the jitter buffer now |
| either | `turn_end{turn, reason}` | done, timeout, cancelled, muted, error. The device stops sending at once. |
| dev → srv | `mute{state}` | On change and in hello |
| srv → dev | `sound.play{sound, volume?, minutes?}`, `sound.stop{}`, `sound.volume{level}` | From tools or the screen |
| srv → dev | `sound.fetch{id, url, size, hash, then_play}` | The device lacks that sound: download it (HTTP, into PSRAM), play it, then cache it |
| dev → srv | `sound.fetched{id, ok, error?}` | After the download and hash check |
| dev → srv | `sound.state{playing, sound, volume, ends_at}` | On every change |
| srv → dev | `timers{list}` | Whole list on any change (it's tiny) |
| dev → srv | `timer.rang{id}` | The device rang a timer (online or not) |
| srv → dev | `say{text_id}` / binary frames with `turn = 0` | An announcement outside a turn (timer label) |
| either | `ping{}` / `pong{}` | Every 10 s; 3 missed = dead link |

A **tap to talk** on the screen arrives at the server as `tap_listen`; the server sends the paired satellite
`turn_start{turn, tap:true}` without a `wake`, and the satellite opens its mic exactly as after a wake word.

**Wake arbitration (if a second satellite is ever added).** With one voice nightstand this never triggers; the
server keeps it so a second satellite needs no protocol change. Two satellites may hear one wake word. The server waits 150 ms after the
first `wake` and gives the turn to the highest `score` (ties: the device whose `room` matches the last turn); the
others get `turn_reject`. The 150 ms is spent anyway while the pre-roll is buffered, so it costs no latency. A
satellite never sends audio before `turn_start`.

### Screen messages

`ws://<server>/v1/screen?name=nightstand-ryan`, same token scheme. JSON only.

| Direction | Message |
|---|---|
| srv → scr | `state{phase: idle/listening/thinking/speaking, turn}` |
| srv → scr | `level{db}` at 10 Hz while listening (from the mic frames) |
| srv → scr | `heard{text, final}` |
| srv → scr | `reply{text, final}` |
| srv → scr | `timers{list}` (with ends_at in server time; the screen counts down itself) |
| srv → scr | `mute{state}`, `sound{playing, sound, volume, ends_at}`, `satellite{online}` |
| srv → scr | `sounds{catalog:[{id, display, icon, offline}], default, last}` (on connect and when it changes) |
| scr → srv | `tap_listen{}`, `cancel{}`, `sound.toggle{}`, `sound.play{sound}`, `sound.volume{level}`, `sound.minutes{n}`, `timer.cancel{id}` |

### Reconnects

- Both ends treat the link as dead after 30 s without a pong. The device reconnects with backoff: 1 s, 2 s, 4 s …
  capped at 30 s, plus jitter. A screen's link (`/v1/screen`) is dead only after 45 s with nothing from the server
  (screen side, `core/link_liveness.h`) or 60 s with nothing from the screen (server side): a doorbell frame on a weak
  link can hold the pong back for 20 s ([protocol-2.md](protocol-2.md)).
- **A turn never survives a reconnect.** If the link drops mid-turn, the device ends it locally (a short "sorry,
  I lost the connection" clip from flash) and the server discards it.
- A playing sleep sound and device timers are not touched by a disconnect.
- On reconnect the device sends `hello` with its current mute, sound and timers hash; the server re-sends timers if
  the hash differs. The server is the source of truth for timers; the device for mute and sound.
- The screen shows "voice offline" in its status line while its link or its satellite's link is down.

## Screen integration

The screen keeps its MQTT link to the NSPanel add-on exactly as it is. Voice is a second, independent client:

- A new `src/board/voice_link.*` runs a WebSocket client on the same network task as MQTT (the rule stands: the UI
  loop never waits on the network). Server URL and token are two new fields in the setup portal.
- A new `src/core/voice_state.*` (portable, unit tested) holds what the overlay shows; `src/ui/voice_overlay.cpp`
  draws it on LVGL's top layer, above whatever add-on page is showing. The add-on doesn't know it exists.
- If the voice server is down, the screen behaves exactly as today plus a small "voice offline" mark.

**What it shows.**
- **Listening:** the overlay takes the whole screen (below the header marks): a mic with a live level meter on
  the left, then the words heard as they come.
- **Thinking / speaking:** the heard text stays; the answer appears under it in full, never cut off. An answer
  longer than the screen scrolls by touch (a scrollbar shows when there is more). While it is spoken the view
  follows the speech, estimated at ~15 characters a second from when speaking began, keeping the words being said
  in the upper third; it only ever scrolls down, and stops following once a finger touches the overlay.
- **Refused:** a safe-mode refusal (`refused{text}`, e.g. unlocking the door) shows in the server's own words, in
  amber above the answer, whatever the model says. A server `error` shows the same way.
- **Going away.** A tap (not a drag: scrolling never counts as a tap) cancels an open turn and hides the overlay
  at once. Otherwise it stays 8 s after the turn ends plus reading time for the answer (50 ms a character, at
  most 52 s more), counted from the later of the turn's end and the last touch, so it never goes while a finger
  is on it or soon after. A new question (a new turn, or a follow-up's first words) starts again at the top.
- **Instructions stay** (Ryan, Dec 14: "for instructions we need to keep instructions on the screen and have some
  way for the user to scroll and close them"). A final answer that doesn't fit on the screen (measured as drawn, so
  it depends on the board) or reads as a list of steps (two or more lines starting `1.`, `2)`, `-`, `*`, a bullet
  or `Step 3`) is *held* when the turn ends (or when a follow-up's first words replace it): it stays on the screen
  with a close button where the mic was, scrolls by touch, and goes only when the close button is tapped, when
  "close" / "close that" / "done" is said (the server's `close`), or 15 minutes after the last touch on it
  (`VoiceState::kHoldMs`, from when it was held if never touched). A tap on it does nothing (a messy hand while
  cooking must not lose it); holding a finger on it asks something, like the clock does. The screen tells the
  server with `reading{on}` while one is held, which is what lets "close" and "done" close it.
  - A new turn shows over it as usual. A turn that ends with no answer (a bare "stop", "stop listening", "never
    mind", a timeout, or one tapped away) goes straight back to it, scrolled where it was left. Any new answer
    replaces it (held again if it is long too). A ringing timer or alarm shows over it (the chips stay in the
    header, the alert turn's announcement shows as usual) and leaves it held. An add-on notification
    (`popupNotify`) takes the screen while it is up; the held answer comes back after.
  - The backlight treats a held answer as in use: the add-on's active level under the light sensor rather than
    the dim (screensaver) level, and in a dark room the readable floor rather than off (the panel never blanks
    under it). The screensaver may come up beneath it; a touch on the overlay scrolls it instead of leaving the
    screensaver, and the page header's dead band doesn't apply to the overlay.
- **Recipes** (Ryan, Dec 14: "more like a recipe, with ingredients and instructions"). The server's `show_recipe`
  tool sends `recipe{title, serves?, time?, ingredients[], steps[]}` before the spoken reply, already cleaned up
  (no bullets, numbers or markdown in the items, fractions the font can draw). The overlay draws it in place of
  the reply: the title in 30 EU type, "Serves 8 · 1 hour 15 minutes" dimmed, then *Ingredients* and
  *Instructions* in the accent colour, each ingredient on its own line after a bullet and each step after its
  number, wrapped with a hanging indent, all in the 22 EU reply type, so it can be followed from across a
  kitchen. The spoken summary ("...it's on the screen") isn't shown with it. A recipe is always held (above),
  whether or not it fits; a recipe with no ingredients and no steps is ignored, and at most 40 ingredients and 25
  steps are drawn. `tools/render` draws it from `@voice` lines (`tools/render/voice.txt`).

  ![A recipe held on the 7" CrowPanel](voice/img/screen_recipe_held.png)
  ![Numbered instructions with a hanging indent](voice/img/screen_recipe_steps.png)

- **A follow-up that hears nothing keeps the answer** (Ryan, Dec 14: "when the mic times out the instructions
  disappear"). After an answer the server listens for a follow-up; when noise opens that window and the
  speech-to-text hears nothing, it sends an empty `heard`, `thinking`, an empty final `reply` and `idle`. The
  screen used to take the empty `heard` as the follow-up's first words and drop the answer, and an answer that
  wasn't long enough to hold went at once. Now only words replace an answer, an empty reply never wipes one, and
  if a follow-up's words come to nothing (a partial "uh", then an empty transcript) the answer before it comes
  back. The answer then lingers or is held exactly as if the follow-up never happened.
- **Timers:** a small countdown chip in the header area for each running timer; tap it to cancel.
- **Mute:** a crossed-out mic in the header while muted, on every page.
- **Sleep sounds:** a tile on the home page under the clock (drawn by the firmware, like the clock: it's not an HA
  entity, so it can't come from the add-on), showing the current or default sound's icon. Tap toggles; long-press
  opens a popup with the list of sounds from the catalog, volume and sleep timer. While a sound plays, the tile shows
  its name, the volume and the time left.

**Tap to talk.** Tap the clock on the home page, or long-press (600 ms) on the page background of an awake screen.
(As built: the background only, because a long-press on a tile already opens its detail popup.) The existing rule
still holds: the first tap on a sleeping or dark screen only wakes it.

**As built in phase 0** (`src/core/voice_state.*` with native tests, `src/board/voice_link.*` on its own task with
the links2004 WebSockets library, `src/ui/voice_overlay.cpp`): the sleep-sound tile sits right of the clock rather
than under it (the date and the tile row leave no room below), the timer chips are centred at the top of every
page, the mute mark sits left of the MQTT offline mark, and a small crossed-out mic at the top left is the
"voice offline" mark. The settings page has the fields voice server (`wss://host:8766`, or `ws://host:8765` while the server allows
plain), voice token and voice certificate pin; the
screen connected with its panel name, so the voice server's `screen:` name had to match it. Not yet run on a real
screen. (Since 2026-12-17 the screen connects as its hardware device ID instead, `nightstand-xxxxxx`:
[pairing.md](pairing.md#the-device-id).)

**Full-screen answers** (after the first run on the spare screen, where a long answer was cut off in the old
bottom bar): the overlay above. Nothing on the screen's side shortens an answer: each `reply` carries the whole
text so far and the screen keeps all of it. The limits that remain are the links2004 WebSocket library's 15 KB
frame cap (a bigger message drops the link; a reply is far smaller, ~2 KB at the brains' 400-token
`max_tokens`) and Roboto's Latin subset (a character outside it draws as nothing). The inbound queue (32
messages) sheds `level` readings first when the UI loop falls behind, so a state change or the final reply is
never the one dropped.

**At night.** A voice turn wakes the screen only to its readable floor, not the add-on's active level; in a dark
room the overlay draws dim text on black. When the turn ends the screen goes back to dark on the usual timeout.

## Turn lifecycle and timing

```
idle ── wake word / tap ──▶ arbitration (150 ms) ──▶ listening ──▶ end of speech ──▶ thinking
  ▲                                                     ▲                               │
  │                                                     └──── follow-up (5 s) ◀── speaking
  └──────────── timeout / done / cancelled / muted ◀───────────────────────────────────┘
```

On the wake word the device plays a soft tick from flash (under 150 ms after the word ends) and ducks any sleep sound.
The tick is quiet and short; at night it follows the sleep-sound volume (open question 14).

### Latency budget

Measured from the end of the user's speech to the first sound of the reply (what people feel as "it's slow"),
for a typical HA command with one tool call.

| Stage | Chain brain | Realtime brain |
|---|---|---|
| Wake word → tick | ≤ 150 ms (local) | ≤ 150 ms |
| End of speech detected (VAD silence) | 300–500 ms | 300–500 ms (vendor VAD) |
| STT final after end of speech | 100–250 ms | — |
| LLM to tool call (first pass) | 300–600 ms | 300–700 ms (in the model) |
| HA call | 50–150 ms | 50–150 ms |
| LLM to first reply words (second pass) | 200–400 ms | (included) |
| TTS first audio | 100–250 ms | — |
| Network + device jitter buffer | 80–120 ms | 80–120 ms |
| **End of speech → first reply audio** | **~1.1–2.2 s** | **~0.8–1.6 s** |

**Targets** (checked by the eval harness and the turn log, p50 / p90):
- Wake word → tick: 150 / 250 ms.
- End of speech → first reply audio: chain 1.3 / 2.0 s, realtime 1.0 / 1.6 s.
- End of speech → the light actually changes: 1.0 / 1.5 s (the HA call goes out before the reply is spoken).
- Sleep sounds: end of "play ocean noise" → sound starting: 1.2 / 1.8 s. A sound that must be fetched first:
  2.5 / 3.5 s.

The ranges are estimates from vendor docs and experience, not measurements here; phase 0 measures them. The chain
brain's biggest lever is endpointing (how much silence counts as done); the turn log records it so we can tune it.

## Evals

Built in from day one, in the server repo.

### Turn log

Every turn, live or eval, writes one record (SQLite, plus a JSONL export):

- ids: turn, device, room, brain name, model ids, prompt hash, entity file hash, tool set version, firmware version
- what it heard (partial and final), the end-of-speech time
- every model request and decision: tool calls with arguments, tool results, errors
- the reply text
- timestamps for each stage, and the derived latencies (the table above)
- the turn's mic audio (16 kHz, stored as Opus) and reply audio, kept `keep_audio_days` (default 14) unless
  promoted to an eval case
- a free-text note and a thumbs up/down that can be added later from the web page

### Eval cases

```yaml
# evals/cases/lights.yaml
- id: bedroom-lamp-off-left
  device: voice-ryan
  audio: audio/lamp_off_ryan_01.wav      # or: say: "turn off my lamp"  (synthesised, see below)
  state: { light.bedside_left: on }      # fake HA starting state
  expect:
    calls:
      - ha_control: { entity: light.bedside_left, action: turn_off }
    no_calls_to: [light.bedside_right]
    reply_max_words: 8

- id: ocean-start-night
  device: voice-ryan
  say: "play ocean noise"
  background: ocean@3                    # mixed over the device's own ocean noise at volume 3
  expect:
    calls: [{ play_sound: { sound: ocean } }]

- id: question-capital
  say: "what's the capital of Australia"
  expect:
    reply_contains_any: [Canberra]
    no_tools: true
```

- **Audio sources:** real recordings (promoted from the turn log with `voice-eval capture <turn>`, or recorded on
  purpose by each family member), and synthetic: `say:` text rendered by ElevenLabs in several voices (adult,
  child, fast, mumbled), cached on disk so a run doesn't re-synthesise. Each case can add a background (ocean noise
  at a volume, a fan, TV) mixed at a set level.
- **Text-only cases** (`text:` instead of audio) skip STT, to test prompt and tool behaviour cheaply.
- **Scoring:** structured checks first (which tools, which arguments, which entities, what must not happen, reply
  length). A Claude grader with a short rubric only where an answer can't be checked exactly (general questions).
- **Fake HA:** evals never touch the real house. The fake HA serves the real registry snapshot (taken by
  `voice-ents snapshot`) with per-case starting states, and records service calls for scoring.
- **Sleep-sound phrases in the set from the start:** "play ocean noise", "ocean sounds please", "can you play the
  waves", "white noise", "play the ocean for an hour", "turn the ocean down", "a bit louder", "stop the noise",
  "stop" (while playing, nothing else going on), "play rain", "play the fan" (with and without a real fan exposed in
  the room), "play the ocean instead" (switch), "play rain" with the server's fetch URL unreachable (must say so,
  not go silent), and a wake word + "stop" with the ocean at night volume and at
  volume 8 (measures the AEC problem above).

### Running

```
voice-eval run --brain chain-haiku              # one brain, all cases
voice-eval run --brain chain-haiku,gemini-live  # side by side
voice-eval run --cases ocean*,lights*           # a subset
voice-eval diff <run-a> <run-b>                 # what changed: newly failing, newly passing, latency, cost
```

Each run writes a report (HTML on the server's web page, and markdown) with pass/fail per case, latency p50/p90 per
stage, and cost. The rule: a change to the prompt, a model, a tool or `entities.yaml` is committed only with a
passing run at least as good as the last one; the run id goes in the commit message.

The first set is about 80 cases: 40 HA (every room, "my", ambiguity, confirm, read-only, unknown names), 15 sleep sounds,
10 timers, 10 questions and search, 5 must-refuse (unexposed entities, unlocking the front door).

## Failure modes

| What fails | What the user gets |
|---|---|
| Voice server down or restarting | Wake word still detected; the device plays a stored "I can't reach the server" clip. A playing sleep sound keeps playing; set timers still ring (the device has the list). Screen shows "voice offline"; its add-on pages work as before. |
| Wi-Fi down | As above, and the device reconnects when it's back. |
| Internet down (LAN fine) | The server answers with a short TTS-free clip, "I can't reach the internet right now." HA control can't work either way (the brains are cloud models). Open question 10 covers a local fallback. |
| Cloud model slow or erroring | Chain: one retry, then fall back to the configured backup brain for that turn. Realtime: falls back to the chain brain. Logged with the vendor error. |
| HA down | Tools answer "I can't reach Home Assistant"; questions, timers and sleep sounds still work. |
| Entity file broken | The server keeps the last good one and logs why; `voice-ents check` shows it. |
| Two satellites hear the wake word (only if a second is added) | Arbitration picks one. |
| Turn runs on (TV, noise) | Hard limit `max_turn_seconds` (20 s), then the turn ends. |
| False wake | No speech after it → turn ends after 4 s silently; logged with its score, so false wakes per night can be counted. |
| AEC weak | Ducking still lets commands through; barge-in on TTS off; measured by the eval cases with ocean noise. |
| Power cut | A sleep sound doesn't resume by itself. Timers resume from the server's list once connected. |
| Firmware update fails | Rollback, as on the screen. Updates refused while a sleep sound plays. |

## Security and privacy

- **API keys** (OpenAI, Google, Anthropic, ElevenLabs) and the **HA long-lived token** live only in Komodo
  secrets, interpolated into the stack's environment (`[[ANTHROPIC_API_KEY]]` etc.). They are never in the repo,
  `voice.yaml` or the turn log. The HA token belongs to a dedicated HA user, so it can be revoked on its own.
- **For local development** Ryan runs the server with keys from the secret broker in env mode
  (`asb <name> -- voice-server ...`), so they're never in a file or shell history. Coding agents never get raw keys:
  they use `asb` for any live call, and the eval harness has a replay mode (cached model responses) that needs no
  keys at all.
- **Device tokens:** each satellite and screen has its own random token, set at provisioning, listed (hashed) in
  the server's environment. A token only lets a device act as itself.
- **Network:** the server is on the LAN only, not exposed to the internet. v1 used plain `ws://` on the LAN; since
  Dec 2026 every link is `wss://` (port 8766) with the server's self-signed certificate pinned by its SHA-256
  (nightstand-voice #19; the screen's settings take the pin, blank = the live server's). Plain ws:// stays open on
  the server only until every client has moved.
- **Before the wake word**, mic audio exists only in the XIAO's RAM: a 500 ms ring buffer, overwritten
  continuously. The server can't ask for audio; it only receives frames after it sent `turn_start`, which it only
  sends in answer to a `wake` or a screen tap.
- **Mute** stops the frames at the source (above).
- **Stored audio** is turn audio only, kept 14 days unless promoted to an eval case. The family should know this;
  open question 7.
- **Tool limits** are enforced by the server, not the prompt: unlisted entities don't exist, `read_only`,
  `confirm` and safe mode (no unlock, open or disarm) are checked in code.
- **Out of scope**, as on the screen: signed OTA, secure boot, flash encryption. Anyone with the admin password or
  USB access can reflash the XIAO.

## Family use

- **Voices:** the wake word models and STT are speaker-independent. Children's speech is the weak spot for STT, so
  the eval set has recordings from each family member (with their OK) and synthetic child voices, and reports
  pass rates per speaker.
- **Phrasing:** the system prompt tells the model the household is mixed-age and to keep replies short; the entity
  file gives every device the names people actually use. Misses in the turn log become new aliases or eval cases.
- **Predictability:** one wake word for everyone; replies under ~10 words for commands; the same answer whichever
  nightstand you use.
- **Night:** dim screen, quiet tick, replies at the night volume (the reply volume follows the time of day: a
  quieter level between 21:00 and 07:00, set in `voice.yaml`).

## Where it runs and the new repo

- **Repo:** `rgregg/nightstand-voice` (private). It holds the server, the eval harness, `voice.yaml`,
  `entities.yaml`, the eval cases and the laptop test client. Firmware stays here in `nightstand-screen` (now `TaskTask/homespeak-hardware`). The
  protocol is specified in the server repo (`docs/protocol.md`) and the firmware's parser tests use its examples as
  fixtures.
- **Runs on:** Komodo, as one stack with one container (plus a named volume for SQLite and audio), on the Komodo
  host on the home LAN. Hostnames and the HA URL come from Komodo variables, not the repo (same rule as this repo).
  Image built by GitHub Actions on push to main; Komodo redeploys on a new image.

## Build plan

### Phase 0: now until the XIAO arrives (Dec 21–28)

Everything except the XIAO firmware can be built and tested now.

1. **Server skeleton, HA client, entity file.** `voice-ents check/show/snapshot` against the real HA; write the
   first `entities.yaml` (bedroom, bathroom, a few downstairs).
2. **Laptop client** (`tools/laptop_client.py` in the server repo): speaks the device protocol using a laptop mic
   and speaker, with push-to-talk (space bar) and a local openWakeWord for realism. Plays the ocean loop locally
   so `sound.*` messages can be tested.
3. **Use the ReSpeaker Lite as the laptop's mic** while it still has its USB firmware: same mics, same XMOS
   processing, same 4 Ω speaker (it plays USB audio on its speaker connector). Far-field tests from the bed are real.
4. **Chain brain** (Scribe → Claude → ElevenLabs), then **realtime brains** (through OpenRouter's Realtime API),
   all behind the Brain interface.
5. **Tools:** HA, timers, web search, sounds.
6. **Turn log and the eval harness**, with the first 80 cases and the fake HA. Run all brains; pick the default.
7. **Screen overlay** in this repo, tested on a real screen against the server with the laptop client as the
   satellite.
8. **Sleep sounds:** `sounds.yaml`, `voice-sounds build`, the ocean loop and one more (rain) to test fetching;
   listen to them on the real speaker through the ReSpeaker
   (USB) at night volume on the nightstand, adjust the high-pass.
9. **Komodo stack** with secrets; the server runs there from this phase on.

### Phase 0 status (2026-12-11)

Done and pushed (server: rgregg/nightstand-voice `main`; overlay: this repo `main`). The server repo's
`docs/phase0.md` has the details, the eval numbers and how to run everything.

- Server, HA client, `entities.yaml` (23 entities in bedroom, bathroom and closet, checked against live HA).
- Chain brain on OpenRouter (Claude Haiku 5.5 default, Sonnet 5.5 fallback). Eval set: 97 cases; Haiku passed
  91/92 text cases, the one miss fixed and re-run.
- Realtime brain adapter (OpenRouter Realtime API), tested against a local fake server; live runs blocked until
  OpenRouter enables Realtime for the account.
- Tools (HA, timers, web search, sounds), turn log, eval harness with fake HA, web page.
- Laptop client (`voice-laptop`): ReSpeaker as the mic (selected by name), laptop speakers for replies and sleep
  sounds. Push-to-talk by Enter; optional openWakeWord.
- Sleep sounds: `.nsnd` tooling; ocean (CC0 clips over synthesised surf, 118 s) and rain (synthesised, 75 s);
  a git-ignored local override for listening tests with audio we can't ship.
- Screen overlay (above), built and unit tested. First live run on the spare screen (2026-12-13) worked but cut
  a long answer off in the bottom bar; the overlay is now full screen and scrolls (rendered on the host, not yet
  re-run on the screen).
- Komodo stack prepared (image, compose, secrets plan); not deployed.

Still to do in phase 0: listen to the sounds on the real speaker at night volume, run the laptop client from the
bed, run the full-screen overlay on the real screen, deploy to Komodo, and pick the default brain once a realtime brain can
be run.

### Phase 1: XIAO bring-up (first week after it arrives)

1. Flash the XMOS I2S image over USB (decide 16 vs 48 kHz first, open question 1).
2. `voice` env: I2S in and out, mute switch, NVS, provisioning, OTA. Unit tests for core parts.
3. **AEC bench test** with the ocean loop and TTS. Decide barge-in from the result.
4. Codec volume over I2C, amp enable, the mixer, fades and ducking; the pinned ocean from flash, generated sounds, fetch into PSRAM and the cache slot, sleep timer.
5. microWakeWord port; false-wake count overnight with the ocean playing.
6. WebSocket link, full duplex, reconnects. Replace the laptop client.

### Phase 2: family trial (2 weeks)

Both nightstands live. Watch the turn log daily: promote misses to eval cases, add aliases, tune endpointing.
Meet the latency targets.

### Later work

Later work is tracked as issues, not in this doc:
[homespeak's voice-assistant issues](https://github.com/TaskTask/homespeak/issues?q=is%3Aopen+label%3Avoice-assistant)
(and this repo's issues for the firmware). The old phase 3 list has been built, or each item has its own issue there.
Weather, calendar and the shopping list are built (homespeak #13, #14, #15). Speaker ID is built and enrolled (homespeak #18).
The custom wake word is homespeak #16, and sleep-sound control from the screen when the server is down (open
question 10) is homespeak #17. XMOS updates over I2C were written for the XIAO board and have no issue.

## Open questions

Each has a recommendation; nothing here blocks phase 0 except 3 and 4, which phase 0 answers by measuring.

1. **Which XMOS image?** 48 kHz "micro wake word" v1.1.0 or 16 kHz v1.0.9. *Recommend 48 kHz v1.1.0*: channel 1
   is tuned for the wake word, playback isn't capped at 8 kHz, and it's what the community configs run. Confirm on
   the bench that both channels and playback work before building on it.
2. **Wake word phrase?** *Recommend* starting with stock `hey_jarvis` (short, unusual, few false wakes), then
   training a custom phrase the family picks once the rest works.
3. **Default brain?** *Recommend* the chain brain as default: every step is inspectable, Claude is strongest at
   tool use, and it's the cheapest per turn. Keep a realtime brain configured and in every eval run; switch if it
   wins on the eval set and the family prefers its feel.
4. **Which Claude model in the chain?** *Recommend* running Haiku 5.5, Sonnet 5.5 and Opus 5.5 on the eval set and
   picking the one that passes every must-pass case with the best p90 latency. Expect Haiku 5.5 to be fast enough
   and Sonnet 5.5 to be the safer pick for odd phrasing.
5. **STT vendor for the chain?** *Recommend* ElevenLabs Scribe v2 Realtime (one account with TTS, 16 kHz PCM in,
   VAD commits). Add Deepgram as a second adapter only if eval accuracy on children's voices is poor.
6. **Follow-up without the wake word?** *Recommend* yes, 5 s after each reply, shown on the screen as "listening".
   Set to 0 if it catches bedtime chatter.
7. **Keep turn audio?** *Recommend* 14 days, then deleted unless promoted to an eval case; tell the family.
8. **TLS on the LAN?** *Recommend* not in v1 (same as the screen's MQTT). Add `wss://` through the existing reverse
   proxy if the IoT network ever shares a segment with guests.
9. **If AEC turns out weak?** *Recommend* keep ducking (on by default anyway) and turn barge-in off; report on
   Seeed's issue with our measurements.
10. **Offline control?** *Recommend* (phase 3) the screen sends sleep-sound start/stop/volume straight to the XIAO's
    local endpoint when the server is down, so the most-used nightly action never depends on the server. A local
    STT/LLM fallback is not worth it for now.
11. **Speaker ID?** *Recommend* no for v1. Revisit only if a per-person tool (calendar, "my alarm") needs it.
12. **Repo name?** *Recommend* `rgregg/nightstand-voice`. If the server will later serve other rooms,
    `rgregg/house-voice`.
13. **Resume a sleep sound after a power cut?** *Recommend* no. A device that starts making noise by itself in the
    night is worse than one that stays quiet.
14. **Wake tick at night?** *Recommend* keep it, very quiet, following the sleep-sound volume. The screen alone can't be
    seen with eyes closed.
15. **More than one extra loop on the device?** *Recommend* waiting: start with ocean pinned and one cache slot,
    plus the generated sounds (free). If the family uses two or more loops regularly, shrink the app slots to 2.0 MB
    each and add a second 1.1 MB cache slot.
16. **What does "white noise" mean?** *Recommend* it plays the default (ocean), since that's what the family means
    by it today, unless a sound literally named white noise is added. The alias list in `sounds.yaml` decides, and
    the eval set pins the behaviour.

## Sources and what was checked

Checked against current docs or repos (2026-12-11):

- ReSpeaker Lite XMOS firmware images and versions, channel tuning of the micro wake word image, I2C address 0x42,
  DFU service, `AUDIO_PA_EN` control, TLV320AIC3204 codec: [respeaker/ReSpeaker_Lite](https://github.com/respeaker/ReSpeaker_Lite/),
  [Seeed wiki](https://wiki.seeedstudio.com/xiao_respeaker/), [FAQ](https://wiki.seeedstudio.com/respeaker_lite_faq/).
- The AEC report: [sln_voice_respeaker_lite#2](https://github.com/respeaker/sln_voice_respeaker_lite/issues/2).
- 48 kHz v1.1.0 image used by the community ESPHome config: [formatBCE/Respeaker-Lite-ESPHome-integration](https://github.com/formatBCE/Respeaker-Lite-ESPHome-integration).
- XIAO ESP32-S3: 8 MB flash, 8 MB PSRAM: [Seeed getting started](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started).
- microWakeWord: [ESPHome component](https://esphome.io/components/micro_wake_word/), [models](https://github.com/esphome/micro-wake-word-models),
  [esp-tflite-micro](https://github.com/espressif/esp-tflite-micro), [esp-micro-speech-features](https://components.espressif.com/components/esphome/esp-micro-speech-features/versions/1.2.3/readme).
  No standalone (non-ESPHome) library exists; the port is our work.
- ESP-SR WakeNet9/9s/10 and TTS-trained custom words: [esp-sr README](https://raw.githubusercontent.com/espressif/esp-sr/HEAD/README.md).
- OpenAI Realtime: WebSocket, PCM 24 kHz default, function calling: [Realtime guides](https://developers.openai.com/api/docs/guides/realtime-websockets),
  [function calling](https://developers.openai.com/api/docs/guides/realtime-function-calling).
- Gemini Live: 16 kHz PCM in, 24 kHz out, function calling: [Live API guide](https://ai.google.dev/gemini-api/docs/live-guide).
- ElevenLabs: Scribe v2 Realtime STT ([docs](https://elevenlabs.io/docs/api-reference/speech-to-text/v-1-speech-to-text-realtime)),
  TTS `stream-input` WebSocket with `eleven_flash_v2_5` and `pcm_16000` ([docs](https://elevenlabs.io/docs/eleven-api/websockets)).
- Claude: model ids `claude-haiku-5-5`, `claude-sonnet-5-5`, `claude-opus-5-5`; web search tool
  `web_search_20260318` (Anthropic's API reference, cached 2026-11-03).
- Home Assistant WebSocket API, registry list commands, `call_service`: [developer docs](https://developers.home-assistant.io/docs/api/websocket).
- Komodo `[[SECRET]]` interpolation into stack environments: [komo.do variables](https://komo.do/docs/variables).

Not verified (check during the build):

- Whether OpenRouter's realtime models accept tools (their model pages say Gemini 3.8 Live and GPT Live 1 don't),
  and their audio formats, barge-in and latency: blocked until Realtime access is enabled for the account.
- Whether the XIAO can safely write the TLV320AIC3204's volume registers while the XMOS owns the codec.
- The I2S frame format (bit depth, channel order) of the 48 kHz image: read it off the bench.
- The ElevenLabs Flash latency figure (vendor claims; measure with our own turn log).
- `esp-tflite-micro` building under pioarduino's Arduino + IDF hybrid compile.
- Small-speaker low-frequency limit (no datasheet curve); measure on the plinth.
