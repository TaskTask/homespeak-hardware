# reSpeaker Flex bench test: does its echo cancellation work?

Status: ready to run, not run yet (2026-12-17). The board (reSpeaker Flex XVF3800 Linear-4 with XIAO ESP32-S3) is
ordered; the delivery date is unknown. Everything here builds and its scoring is unit-tested against a simulated
board. Nothing has run on hardware yet.

## What it answers

AEC (echo cancellation) on an XVF3800 driven by a XIAO isn't proven. The forum failures were with external
speakers; ours fires down from the plinth, and every sound goes out through the XIAO's I2S, which the XVF3800 uses
as its echo reference ([flex-fit.md](flex-fit.md) on `rgregg/respeaker-xvf3800-plinth-fit`, "Firmware"). The test
plays music, noise and speech through the Flex's own speaker and records the XVF3800's outputs while it plays,
with AEC on and off. It gives four numbers and a verdict:

1. **Causality.** The echo must reach each mic after the reference reaches the XVF3800, by at most 40 samples (XMOS
   user guide v3.2.1, the AEC causality section). If it doesn't, the AEC can't work until `AUDIO_MGR_SYS_DELAY` is set to
   fix it.
2. **Linear AEC (ERLE).** The echo going into the AEC on mic 0 compared with what's left after it. This is the
   figure the ReSpeaker Lite issue measured at about 2 dB.
3. **Echo suppression on the outputs we'll use.** The comms channel (speech) and the ASR channel (wake word) with
   AEC on compared with AEC off (`SHF_BYPASS`).
4. **Wake word and speech while audio plays.** A synthetic "hey jarvis, what is the capital of Australia?" (Piper,
   the laptop client's test voice) plays six times from the laptop's speaker, where a head on the pillow would be.
   It plays over music at night level and at answer level, over the assistant's own voice (barge-in), and with AEC
   off for comparison. It's scored with openWakeWord's hey_jarvis model as the laptop client scores it: 3 chunks in
   a row at 0.5 or over.

## Where it lives

nightstand-screen, branch `rgregg/flex-bench-test`. The voice firmware will live in this repo too
([voice-assistant-design.md](voice-assistant-design.md)).

| What | Path |
|---|---|
| Bench firmware for the XIAO | `tools/flexbench/firmware/` (`main.cpp`, `xvf3800.h`), PlatformIO env `flex-bench` |
| Host script: drives the board, plays the talker, scores the captures | `tools/flexbench/flexbench.py` |
| Its tests, with a fake board | `tools/flexbench/test_flexbench.py` |
| Test audio (synthetic voices, from Homespeak's tests) | `tools/flexbench/audio/` |

The firmware has no Wi-Fi. It does three things:

- It runs I2S as the slave and measures the rate (16 or 48 kHz) the XVF3800's image sets.
- It plays a signal: white or pink noise, a sweep, or a clip the host uploads (music or speech). The signal goes to
  both channels, at a set RMS level.
- It records the XVF3800's left and right outputs, and what it played, at 16 kHz.

The host reads and writes XVF3800 parameters over I2C through it. Those writes are never saved to the XVF3800's
flash, the script puts back what it changed when it finishes, and a power cycle also clears them. All of this runs
over the XIAO's USB serial port. The protocol is described at the top of `main.cpp`.

## Wiring

None. The "with XIAO" version comes with the XIAO soldered on and the I2S and I2C lines wired: I2S on GPIO7/8/43/44
with the XVF3800 as master, and I2C on GPIO5/6 at 0x2C. You only need to connect:

- **The speaker** to the Flex's speaker connector (JST). Use the Seeed 4 Ω 5 W speaker, the one the plinth uses and
  the one Seeed tuned the AEC for.
- **The mic strip** to the core board, with the FFC cable from the box.
- **The XIAO's USB-C** to the Surface Book. It flashes the board, carries the serial link and powers the board.
  - The plinth design powers the Flex the same way, through the XIAO's 5 V pad.
  - That this is enough is **not verified**. If `info` reports `"i2s_ok": false`, or the board resets at the loud
    steps, also plug a 5 V supply into the Flex's other USB-C (the XMOS one).

## Flashing (USB, from the Surface Book)

The Surface Book is the flashing station. Surface3 does these steps on it.

1. Get the branch: `git clone https://github.com/rgregg/nightstand-screen` (or `git fetch`), then
   `git checkout rgregg/flex-bench-test`.
2. Plug in the XIAO's USB-C. It shows up as a USB serial port (Espressif USB JTAG/serial, `COMn`).
3. Flash it: `pio run -e flex-bench -t upload --upload-port COMn` (about 1 minute; the first build downloads the
   toolchain).
   - If it can't connect: hold the XIAO's **B** (boot) button, tap **R** (reset), let go of B, and flash again.
     Then tap R to start the new firmware.
4. Check it: `pip install numpy pyserial sounddevice`, then `python tools/flexbench/flexbench.py info --port COMn`.
   Look for:
   - `"i2s_ok": true` and `"i2s_rate"` of 16000 or 48000;
   - an `"xvf_version"` such as `1.0.4`;
   - the routing values printed below it.

If the I2S clock is missing, the XVF3800 isn't running an I2S-master image. The "with XIAO" version ships with one,
so this would be a surprise. The fix is to flash `respeaker_flex_i2s_l16k2ch_v1.0.4.bin` from `respeaker/reSpeaker_Flex`
over the XMOS USB-C, as Seeed's Flex wiki describes. **Never flash a `c` (circular) image on the Linear-4.** That step
isn't written out here because we don't expect to need it.

To score the wake word, the machine that scores needs Homespeak's laptop extra (`pip install -e "<homespeak>[laptop]"`).
If the Surface Book doesn't have it, `suite` still records and scores everything else. Copy the run folder to a
machine that has it and run `python tools/flexbench/flexbench.py score <folder>` there.

## Test steps

### In person (Ryan): about 15 minutes, then 12 minutes out of the room

Not Tue–Thu 8 am–6 pm. An evening or the weekend, when the bedroom can be quiet.

1. **Set it up like the plinth (5 min).**
   - Speaker face down on the nightstand, on three small spacers (about 5 mm) so it can breathe.
   - Core board flat above it, parts up, about 25 mm over the nightstand. A box or a stack of books works.
   - Mic strip standing on its long edge at the front, logo side facing the bed.
   - Keep everything else off the nightstand.
2. **Put the Surface Book on the bed (2 min).** Where your head goes, about 1 m from the mics, speaker side towards
   the board. Plug the XIAO into it. Turn off fans, shut the door and the window.
3. **Pick the levels (2 min).**
   - Surface3 runs `levels`: pink noise at −36, −30, −24 and −18 dBFS, 4 s each. Say which one sounds like the
     ocean at night, and which like the assistant answering. The defaults are −30 and −20.
   - Surface3 then plays the talker once on the Surface Book (`flexbench.py talker`). Set the Surface Book's volume so it sounds like you
     talking normally from the pillow.
4. **Leave the room (12 min)** while Surface3 runs `suite`. It's loud at times, and voices in the room spoil the
   numbers.
5. **Optional: your own voice (2 min).** Surface3 runs `suite --only wake-music-night --no-talker --out runs/flex1-ryan`.
   When it prints "say ...", say "hey jarvis, what is the capital of Australia?" six times, about every 5 s.

### Remote (Surface3)

```sh
python tools/flexbench/flexbench.py info   --port COMn
python tools/flexbench/flexbench.py levels --port COMn
python tools/flexbench/flexbench.py talker
python tools/flexbench/flexbench.py suite  --port COMn --out runs/flex1 --night <dBFS> --tts <dBFS>
```

- `suite` runs 18 steps: a quiet floor, causality for each mic, linear AEC at 3 settings, the outputs with AEC on
  and off at 2 levels, the talker over 5 backgrounds, and 40 s of music with nobody talking.
- It saves one 3-channel WAV per step (XVF left, XVF right, what was played), a `manifest.json`, `scores.json` and
  `report.md`. It then puts back the XVF3800 settings it found.
- Music: by default a synthetic track (chords, bass, drums). `--music some.wav` plays a real one (any WAV, any rate,
  cut to 30 s).
- If causality fails, the report suggests an `AUDIO_MGR_SYS_DELAY`. Then run
  `suite --only causality,linear,chain --sys-delay <n> --out runs/flex1-delay<n>` (about 5 min, no one needed).
- Optional speech check: `--transcribe-cmd "<a command that prints a transcript of {wav}>"` scores whether
  "Australia" is heard after each wake. Homespeak's `tools/ws_smoke.py --wav {wav}` does this through the real
  server, but each run asks for your approval (the device token goes through asb), so it is off by default.

Send back `report.md`, and the run folder if anything fails.

## Pass marks

The marks are set from the XMOS guide where it gives one (causality) and from what the voice design needs (the rest).
They are a starting point, to revise once we see real numbers.

| Check | Pass | Why |
|---|---|---|
| Board up | I2S clock at 16 or 48 kHz, XVF3800 version readable over I2C | the rest can't run otherwise |
| Causality | all 4 mics lag the reference by 1–40 samples | XMOS: acausal means no AEC at all |
| Linear AEC (ERLE), pink noise at night level | ≥ 20 dB (10–20 marginal, < 10 fail) | The Lite issue saw about 2 dB. 20 dB is a working linear AEC. |
| Echo suppression, ASR channel, music at night level | ≥ 25 dB less echo with AEC on than off | what the wake word gets |
| Wake word over music, night level | ≥ 5 of 6, no false wakes | the main use: "hey jarvis" over the ocean |
| Wake word over music, answer level | ≥ 5 of 6, no false wakes | talking over a loud sleep sound |
| Wake word over the assistant's own voice | ≥ 4 of 6 | barge-in. If it fails, the realtime brain runs with barge-in off (design doc). |
| False wakes | 0 in 40 s of music at answer level | |
| Speech understood (optional) | the question heard after ≥ 4 of 6 wakes | |

The AEC-off runs aren't marked. They're the baseline: if the wake word does as well with AEC off as on, the echo
wasn't the problem at that level.

## If it fails

- **Acausal or a long lag:** apply the suggested `AUDIO_MGR_SYS_DELAY` and run again (see above). If that works, the
  voice firmware sets it at boot.
- **Causal, but a low ERLE:**
  - Check that the speaker sits under the board and isn't buzzing against anything.
  - Run at the next level down: the amp may be clipping (a non-linear echo can't be cancelled).
  - Try the 48 kHz image (`l48k2ch`).
- **ERLE good, but the wake word fails over music:** that's the beamformer or the noise suppression, not the AEC.
  - Compare the comms and ASR channels in the report.
  - The voice design's fallbacks still apply: ducking the playback when a turn starts, and barge-in off.

## Not covered

- The plinth itself, printed: the test uses the board and speaker as laid out in the plinth.
- Long-term AEC drift, and the XVF3800's tuning profiles.
- Two people talking at once.
