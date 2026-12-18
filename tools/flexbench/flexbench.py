#!/usr/bin/env python3
"""Flex bench: measure the reSpeaker Flex XVF3800's echo cancellation with the XIAO bench firmware.

The procedure, the pass marks and the wiring are in docs/flex-bench-test.md. In short:

    python3 flexbench.py info  --port COM5                  # is the board alive? (I2S clock, XVF3800 version)
    python3 flexbench.py levels --port COM5                 # play pink noise at -36/-30/-24/-18 dBFS, 4 s each
    python3 flexbench.py talker                             # play the talker here once, to set the volume
    python3 flexbench.py suite --port COM5 --out runs/flex1 # the whole test, about 10 minutes, then the report
    python3 flexbench.py score runs/flex1                   # score again (another machine, other options)
    python3 flexbench.py xvf --port COM5 AUDIO_MGR_SYS_DELAY [-24]   # read or write one XVF3800 parameter

`suite` drives the board over its USB serial port, plays the "talker" (a synthetic "hey jarvis, what is the capital
of Australia?") on this computer's own speaker while the Flex plays music or noise, saves every capture as a WAV
with a manifest.json, and scores them into report.md. Nothing it sets is saved to the XVF3800's flash, and it puts
back what it changed at the end; a power cycle also undoes everything.

Needs: numpy; pyserial for the board; sounddevice for the talker (or --no-talker, and a person says it); for the
wake-word score, Homespeak's laptop wake word (`pip install -e "<homespeak>[laptop]"`, which brings onnxruntime and
downloads openWakeWord's hey_jarvis model on first use).
"""
from __future__ import annotations

import argparse
import json
import math
import shlex
import struct
import subprocess
import sys
import threading
import time
import wave
import zlib
from dataclasses import dataclass
from pathlib import Path

import numpy as np

RATE = 16000
HERE = Path(__file__).resolve().parent
AUDIO = HERE / "audio"

# --------------------------------------------------------------------------------------- XVF3800 parameters
# name: (resid, cmdid, count, type). From Seeed's reSpeaker_Flex python_control/xvf_host.py and XMOS's XVF3800
# user guide v3.2.1. Only what the bench uses.
PARAMS: dict[str, tuple[int, int, int, str]] = {
    "VERSION": (48, 0, 3, "uint8"),
    "AIC3104_HP_LEVEL": (48, 11, 1, "uint8"),          # firmware 1.0.4 and later
    "AIC3104_LINEOUT_LEVEL": (48, 12, 1, "uint8"),
    "SHF_BYPASS": (33, 70, 1, "uint8"),                # 1 = the AEC (the whole SHF stage) is bypassed
    "AEC_AECCONVERGED": (33, 3, 1, "int32"),
    "AEC_ASROUTONOFF": (33, 35, 1, "int32"),           # category 7: 0 = AEC residual per mic, 1 = ASR beam
    "AEC_ASROUTGAIN": (33, 36, 1, "float"),
    "AEC_RT60": (33, 9, 1, "float"),
    "AUDIO_MGR_OP_L": (35, 15, 2, "uint8"),            # (category, source) of the left output
    "AUDIO_MGR_OP_R": (35, 19, 2, "uint8"),
    "AUDIO_MGR_SYS_DELAY": (35, 26, 1, "int32"),       # samples; + delays the reference, - delays the mics
    "PP_AGCONOFF": (17, 10, 1, "int32"),
    "PP_AGCGAIN": (17, 13, 1, "float"),
    "PP_ECHOONOFF": (17, 23, 1, "int32"),
}
SIZES = {"uint8": 1, "int32": 4, "uint32": 4, "float": 4}
FMT = {"uint8": "B", "int32": "i", "uint32": "I", "float": "f"}

# Output mux (category, source), XVF3800 user guide table 3.2.
MUX_MIC = 3          # amplified mic with system delay: what goes into the AEC (source = mic 0..3)
MUX_REF = 5          # far-end reference with system delay
MUX_RESID_ASR = 7    # AEC residual of a mic (ASROUTONOFF 0) or the ASR beam (ASROUTONOFF 1)
MUX_COMMS = 8        # the processed "comms" output (auto-select beam), the left default

# Routes: name -> {param: value}. Every capture records the route it used.
def route(name: str, mic: int = 0) -> dict[str, list]:
    if name == "causality":    # the XMOS procedure: mic (left) against the reference (right)
        return {"AUDIO_MGR_OP_L": [MUX_MIC, mic], "AUDIO_MGR_OP_R": [MUX_REF, 0], "AEC_ASROUTONOFF": [0]}
    if name == "linear":       # mic 0's AEC residual (left) against mic 0 going into the AEC (right): ERLE
        return {"AUDIO_MGR_OP_L": [MUX_RESID_ASR, 0], "AUDIO_MGR_OP_R": [MUX_MIC, 0], "AEC_ASROUTONOFF": [0]}
    if name == "product":      # what the voice firmware will use: comms (left, for speech) and ASR (right, wake word)
        return {"AUDIO_MGR_OP_L": [MUX_COMMS, 0], "AUDIO_MGR_OP_R": [MUX_RESID_ASR, 3], "AEC_ASROUTONOFF": [1]}
    raise ValueError(name)


def encode(name: str, values: list) -> bytes:
    _, _, count, typ = PARAMS[name]
    if len(values) != count:
        raise ValueError(f"{name} takes {count} value(s)")
    return b"".join(struct.pack("<" + FMT[typ], float(v) if typ == "float" else int(v)) for v in values)


def decode(name: str, raw: bytes) -> list:
    _, _, count, typ = PARAMS[name]
    n = SIZES[typ]
    vals = [struct.unpack("<" + FMT[typ], raw[i * n:(i + 1) * n])[0] for i in range(count)]
    return [round(v, 4) if typ == "float" else v for v in vals]


# --------------------------------------------------------------------------------------- the board
class Board:
    """The bench firmware's serial protocol (tools/flexbench/firmware/main.cpp)."""

    def __init__(self, port: str):
        import serial          # pyserial
        self.s = serial.Serial(port, 115200, timeout=10)
        time.sleep(0.3)
        self.s.reset_input_buffer()

    def _reply(self, timeout: float = 10) -> dict:
        self.s.timeout = timeout
        while True:
            line = self.s.readline()
            if not line:
                raise TimeoutError("no reply from the board")
            text = line.decode(errors="replace").strip()
            if text.startswith("OK "):
                return json.loads(text[3:])
            if text.startswith("ERR "):
                raise RuntimeError(f"board: {text[4:]}")
            # anything else (the boot banner) is ignored

    def cmd(self, line: str, timeout: float = 10) -> dict:
        self.s.write((line + "\n").encode())
        return self._reply(timeout)

    def info(self) -> dict:
        return self.cmd("info")

    def get(self, name: str) -> list:
        resid, cmd, count, typ = PARAMS[name]
        r = self.cmd(f"xvf r {resid} {cmd} {count * SIZES[typ]}")
        return decode(name, bytes.fromhex(r["hex"]))

    def set(self, name: str, values: list) -> None:
        resid, cmd, _, _ = PARAMS[name]
        self.cmd(f"xvf w {resid} {cmd} {encode(name, values).hex()}")

    def upload(self, pcm: np.ndarray) -> dict:
        data = pcm.astype("<i2").tobytes()
        self.s.write(f"upload {len(data)}\n".encode())
        self.s.timeout = 10
        while True:
            line = self.s.readline().decode(errors="replace").strip()
            if line == "READY":
                break
            if line.startswith("ERR"):
                raise RuntimeError(line)
            if not line:
                raise TimeoutError("upload: no READY")
        for i in range(0, len(data), 4096):
            self.s.write(data[i:i + 4096])
            ack = self.s.readline().decode(errors="replace").strip()
            if not ack.startswith("K "):
                raise RuntimeError(f"upload: {ack!r}")
        return self._reply()

    def run(self, src: str, rms_dbfs: float, seconds: float, lead_ms: int, tail_ms: int) -> dict:
        return self.cmd(f"run {src} {rms_dbfs:.1f} {seconds:.2f} {lead_ms} {tail_ms}", timeout=seconds + 15)

    def dump(self) -> np.ndarray:
        """The last capture as an (n, 3) int16 array: XVF left, XVF right, what was played."""
        for attempt in range(3):
            head = self.cmd("dump")
            self.s.timeout = 30
            raw = self.s.read(head["bytes"])
            if len(raw) == head["bytes"] and zlib.crc32(raw) == head["crc32"]:
                return np.frombuffer(raw, "<i2").reshape(-1, head["channels"]).copy()
            print(f"  dump: {len(raw)} of {head['bytes']} bytes or a bad CRC; again", file=sys.stderr)
            time.sleep(0.5)
            self.s.reset_input_buffer()
        raise RuntimeError("dump failed three times")


# --------------------------------------------------------------------------------------- audio helpers
def read_wav(path: Path) -> np.ndarray:
    with wave.open(str(path)) as w:
        if w.getsampwidth() != 2:
            raise SystemExit(f"{path}: needs 16-bit PCM")
        x = np.frombuffer(w.readframes(w.getnframes()), "<i2").reshape(-1, w.getnchannels())
        rate = w.getframerate()
    x = x.astype(np.float64).mean(axis=1) if x.shape[1] > 1 else x[:, 0].astype(np.float64)
    if rate != RATE:
        n = int(round(len(x) * RATE / rate))
        x = np.interp(np.linspace(0, len(x) - 1, n), np.arange(len(x)), x)
    return np.clip(np.round(x), -32768, 32767).astype(np.int16)


def write_wav(path: Path, x: np.ndarray) -> None:
    x = np.asarray(x, dtype="<i2")
    if x.ndim == 1:
        x = x[:, None]
    with wave.open(str(path), "wb") as w:
        w.setnchannels(x.shape[1])
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(x.tobytes())


def read_capture(path: Path) -> np.ndarray:
    """A capture WAV as an (n, 3) int16 array: XVF left, XVF right, what was played."""
    with wave.open(str(path)) as w:
        return np.frombuffer(w.readframes(w.getnframes()), "<i2").reshape(-1, w.getnchannels())


def synth_music(seconds: float = 30, seed: int = 7) -> np.ndarray:
    """A stand-in for music when no file is given: chords with harmonics, a bass line and soft drums, so the echo
    has tones, transients and a moving spectrum (broadband noise alone flatters an AEC)."""
    rng = np.random.default_rng(seed)
    n = int(seconds * RATE)
    t = np.arange(n) / RATE
    out = np.zeros(n)
    beat = 0.5
    chords = [(220.0, 277.2, 329.6), (196.0, 246.9, 293.7), (174.6, 220.0, 261.6), (196.0, 246.9, 311.1)]
    for b in range(int(seconds / beat)):
        s, e = int(b * beat * RATE), min(n, int((b + 1) * beat * RATE))
        tt = t[s:e] - t[s]
        env = np.exp(-tt * 3)
        for f in chords[(b // 4) % len(chords)]:
            for h, a in ((1, 1.0), (2, 0.4), (3, 0.2), (5, 0.08)):
                out[s:e] += 0.12 * a * env * np.sin(2 * np.pi * f * h * tt)
        out[s:e] += 0.3 * np.exp(-tt * 8) * np.sin(2 * np.pi * chords[(b // 4) % len(chords)][0] / 2 * tt)
        if b % 2 == 0:   # kick
            out[s:e] += 0.5 * np.exp(-tt * 25) * np.sin(2 * np.pi * (60 + 80 * np.exp(-tt * 30)) * tt)
        else:            # snare-ish
            out[s:e] += 0.15 * np.exp(-tt * 20) * rng.standard_normal(e - s)
        hs = s + int(beat / 2 * RATE)   # hi-hat on the off-beat
        if hs < e:
            m = e - hs
            hat = rng.standard_normal(m) * np.exp(-np.arange(m) / RATE * 60)
            out[hs:e] += 0.05 * np.diff(np.concatenate([[0], hat]))
    out /= np.max(np.abs(out)) + 1e-9
    return np.round(out * 20000).astype(np.int16)


@dataclass
class Talker:
    """The talker track: (wake word, a short gap, the question, a pause) x reps. `starts` are seconds from the
    track's start at which each wake word begins; `wake_end` is how long the wake word itself is."""
    pcm: np.ndarray
    starts: list[float]
    wake_end: float
    expect: str


def talker_track(reps: int = 6, gap: float = 0.35, pause: float = 2.3) -> Talker:
    wake = read_wav(AUDIO / "hey_jarvis.wav")
    ask = read_wav(AUDIO / "capital-of-australia.wav")
    one = np.concatenate([wake, np.zeros(int(gap * RATE), np.int16), ask, np.zeros(int(pause * RATE), np.int16)])
    period = len(one) / RATE
    return Talker(np.tile(one, reps), [k * period for k in range(reps)], len(wake) / RATE, "australia")


def play_on_host(pcm: np.ndarray, delay: float, device: int | str | None, done: list) -> threading.Thread:
    """Play the talker on this computer's speaker `delay` seconds from now, in a thread. `done` gets the
    monotonic time playback was started."""
    import sounddevice as sd

    def go():
        time.sleep(delay)
        done.append(time.monotonic())
        sd.play(pcm.astype(np.float32) / 32768, RATE, device=device, blocking=True)

    th = threading.Thread(target=go, daemon=True)
    th.start()
    return th


# --------------------------------------------------------------------------------------- the suite
# Each step: (id, what it measures, route, source, level ("night"/"tts"/dBFS), seconds, lead_ms, tail_ms, extra)
def plan(args) -> list[dict]:
    steps: list[dict] = [
        {"id": "floor", "what": "quiet room, processed outputs", "route": "product", "src": "silence",
         "level": "night", "seconds": 8, "lead_ms": 0, "tail_ms": 0},
    ]
    for m in range(4):
        steps.append({"id": f"causality-mic{m}", "what": f"mic {m} against the reference (white noise)",
                      "route": "causality", "mic": m, "src": "white", "level": "tts", "seconds": 14,
                      "lead_ms": 3000, "tail_ms": 3000})
    for src, lvl in (("pink", "night"), ("pink", "tts"), ("music", "tts")):
        steps.append({"id": f"linear-{src}-{lvl}", "what": f"linear AEC on mic 0, {src} at {lvl} level",
                      "route": "linear", "src": src, "level": lvl, "seconds": 20, "lead_ms": 3000, "tail_ms": 1000})
    for lvl in ("night", "tts"):
        for bypass in (0, 1):
            steps.append({"id": f"chain-music-{lvl}-{'off' if bypass else 'on'}",
                          "what": f"processed outputs, music at {lvl} level, AEC {'off' if bypass else 'on'}",
                          "route": "product", "src": "music", "level": lvl, "bypass": bypass, "seconds": 20,
                          "lead_ms": 3000, "tail_ms": 1000})
    talk = [("music", "night", 0), ("music", "tts", 0), ("speech", "tts", 0), ("music", "night", 1)]
    for src, lvl, bypass in talk:
        steps.append({"id": f"wake-{src}-{lvl}-{'off' if bypass else 'on'}",
                      "what": f"talker over {src} at {lvl} level, AEC {'off' if bypass else 'on'}",
                      "route": "product", "src": src, "level": lvl, "bypass": bypass, "seconds": 40,
                      "lead_ms": 1000, "tail_ms": 0, "talker": True})
    steps.append({"id": "wake-quiet-on", "what": "talker with nothing playing", "route": "product",
                  "src": "silence", "level": "night", "seconds": 40, "lead_ms": 0, "tail_ms": 0, "talker": True})
    steps.append({"id": "false-music-tts-on", "what": "music at tts level, nobody talking (false wakes)",
                  "route": "product", "src": "music", "level": "tts", "seconds": 40, "lead_ms": 1000, "tail_ms": 0})
    if args.only:
        keep = set(args.only.split(","))
        steps = [s for s in steps if any(s["id"].startswith(k) for k in keep)]
    return steps


def cmd_suite(args) -> None:
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    levels = {"night": args.night, "tts": args.tts}
    b = Board(args.port)
    info = b.info()
    print(f"board: {info}")
    if not info.get("i2s_ok"):
        raise SystemExit("no I2S clock from the XVF3800: is it running Seeed's I2S image? (docs/flex-bench-test.md)")
    touched = ["AUDIO_MGR_OP_L", "AUDIO_MGR_OP_R", "AEC_ASROUTONOFF", "SHF_BYPASS", "AUDIO_MGR_SYS_DELAY"]
    original = {n: b.get(n) for n in touched}
    print(f"XVF3800 as found: {original}")
    if args.sys_delay is not None:
        b.set("AUDIO_MGR_SYS_DELAY", [args.sys_delay])

    music = read_wav(Path(args.music)) if args.music else synth_music(35)
    # The assistant's own voice, for barge-in: other questions than the talker's, so the talker's words can't be
    # mistaken for their echo.
    speech = np.concatenate([np.concatenate([read_wav(AUDIO / f"{n}.wav"), np.zeros(int(0.6 * RATE), np.int16)])
                             for _ in range(6) for n in ("feet-in-miles", "hesitant-time", "play-ocean-noise")])
    uploaded = None
    talker = talker_track()
    manifest = {"info": info, "xvf_as_found": original, "levels": levels, "music": args.music or "synthetic",
                "sys_delay": b.get("AUDIO_MGR_SYS_DELAY")[0], "talker": None if args.no_talker else
                {"starts": talker.starts, "wake_end": talker.wake_end, "expect": talker.expect,
                 "offset": args.talker_offset}, "steps": []}
    write_wav(out / "talker.wav", talker.pcm)
    try:
        for st in plan(args):
            r = route(st["route"], st.get("mic", 0))
            for name, val in r.items():
                b.set(name, val)
            b.set("SHF_BYPASS", [st.get("bypass", 0)])
            src = st["src"]
            if src in ("music", "speech"):
                if uploaded != src:
                    clip = music if src == "music" else speech
                    b.upload(clip[: 30 * RATE])
                    uploaded = src
                src = "upload"
            level = levels[st["level"]] if isinstance(st["level"], str) else st["level"]
            time.sleep(0.5)   # let the route settle
            print(f"{st['id']}: {st['what']} ({st['seconds']} s)", flush=True)
            started: list[float] = []
            th = None
            if st.get("talker") and not args.no_talker:
                th = play_on_host(talker.pcm, args.talker_offset, args.talker_device, started)
            elif st.get("talker"):
                print(f"  say \"hey jarvis, what is the capital of Australia?\" {len(talker.starts)} times, "
                      f"about every {talker.starts[1]:.0f} s, starting now", flush=True)
            t_run = time.monotonic()
            res = b.run(src, level, st["seconds"], st["lead_ms"], st["tail_ms"])
            if th:
                th.join(timeout=5)
            cap = b.dump()
            conv = b.get("AEC_AECCONVERGED")[0]
            write_wav(out / f"{st['id']}.wav", cap)
            rec = dict(st, level_dbfs=level, route_set=r, result=res, aec_converged=conv,
                       talker_at=(started[0] - t_run) if started else None)
            manifest["steps"].append(rec)
            (out / "manifest.json").write_text(json.dumps(manifest, indent=1))
            print(f"  levels L/R/played {res['rms_dbfs']} dBFS, converged {conv}", flush=True)
    finally:
        for name, val in original.items():
            try:
                b.set(name, val)
            except Exception as e:          # noqa: BLE001 (best effort: a power cycle also restores them)
                print(f"could not restore {name}: {e}", file=sys.stderr)
    print(f"captures in {out}")
    report = score_dir(out, args)
    print(report)


def cmd_levels(args) -> None:
    b = Board(args.port)
    b.set("SHF_BYPASS", [0])
    for lvl in args.dbfs:
        print(f"pink noise at {lvl} dBFS RMS", flush=True)
        b.run("pink", lvl, 4, 0, 0)
        time.sleep(1)


def cmd_talker(args) -> None:
    """Play the talker track once on this computer, to set its volume to a normal speaking voice."""
    done: list[float] = []
    play_on_host(talker_track().pcm, 0, args.device, done).join()


def cmd_info(args) -> None:
    b = Board(args.port)
    print(json.dumps(b.info(), indent=1))
    for n in ("VERSION", "AUDIO_MGR_OP_L", "AUDIO_MGR_OP_R", "AEC_ASROUTONOFF", "SHF_BYPASS", "AUDIO_MGR_SYS_DELAY",
              "PP_AGCONOFF", "AEC_AECCONVERGED"):
        try:
            print(f"{n:24} {b.get(n)}")
        except Exception as e:              # noqa: BLE001
            print(f"{n:24} error: {e}")


def cmd_xvf(args) -> None:
    b = Board(args.port)
    if args.values:
        b.set(args.name, [float(v) if "." in v else int(v) for v in args.values])
    print(f"{args.name} = {b.get(args.name)}")


# --------------------------------------------------------------------------------------- scoring
def db(p: float) -> float:
    return 10 * math.log10(max(p, 1e-12))


def power(x: np.ndarray) -> float:
    x = np.asarray(x, np.float64) / 32768
    return float(np.mean(x * x)) if len(x) else 0.0


def windows(st: dict) -> tuple[slice, slice]:
    """(quiet, playing) sample ranges of a capture: before the signal, and the signal after 3 s to converge."""
    lead = int(st["lead_ms"] * RATE / 1000)
    end = int(st["seconds"] * RATE) - int(st["tail_ms"] * RATE / 1000)
    return slice(0, lead), slice(min(end, lead + 3 * RATE), end)


def delay_samples(mic: np.ndarray, ref: np.ndarray, max_lag: int = 400) -> tuple[int, float]:
    """How many samples the mic lags the reference (negative: the mic comes first, which the AEC can't cancel),
    and the normalised peak height."""
    a = np.asarray(mic, np.float64)
    b = np.asarray(ref, np.float64)
    n = 1 << int(math.ceil(math.log2(len(a) + len(b))))
    c = np.fft.irfft(np.fft.rfft(a, n) * np.conj(np.fft.rfft(b, n)), n)
    lags = np.concatenate([np.arange(0, max_lag + 1), np.arange(-max_lag, 0)])
    vals = np.concatenate([c[: max_lag + 1], c[-max_lag:]])
    i = int(np.argmax(np.abs(vals)))
    norm = math.sqrt(float(np.dot(a, a)) * float(np.dot(b, b))) or 1.0
    return int(lags[i]), float(abs(vals[i]) / norm)


def erle(resid: np.ndarray, mic: np.ndarray, quiet: slice, play: slice) -> dict:
    """Echo return loss enhancement: the echo going into the AEC over the echo left after it, each with the quiet
    room's floor taken off. If the residual is down at the floor, the ERLE is at least the figure shown."""
    p_mic = power(mic[play]) - power(mic[quiet])
    p_res = power(resid[play]) - power(resid[quiet])
    at_floor = p_res <= 0.26 * power(resid[quiet])       # within 1 dB of the floor
    p_res = max(p_res, 0.26 * power(resid[quiet]), 1e-12)
    return {"erle_db": round(db(p_mic) - db(p_res), 1), "at_floor": bool(at_floor),
            "echo_in_dbfs": round(db(power(mic[play])), 1), "residual_dbfs": round(db(power(resid[play])), 1),
            "floor_dbfs": round(db(power(resid[quiet])), 1)}


def erle_track(resid: np.ndarray, mic: np.ndarray, lead: int, end: int) -> list[float]:
    """ERLE second by second from the start of playback: how fast it converges."""
    out = []
    for s in range(lead, end - RATE + 1, RATE):
        out.append(round(db(power(mic[s:s + RATE])) - db(power(resid[s:s + RATE])), 1))
    return out


def wake_hits(x: np.ndarray, engine=None, threshold: float = 0.5, patience: int = 3) -> list[tuple[float, float]]:
    """(time, best score) of each wake, as Homespeak's laptop client decides one: `patience` 80 ms chunks in a row
    at or over the threshold, then 2 s before the next."""
    if engine is None:
        from homespeak.voice.laptop.wakeword import OnnxWakeEngine
        engine = OnnxWakeEngine("hey_jarvis")
    engine.reset()
    hits, run, best, cool = [], 0, 0.0, -1.0
    for i in range(0, len(x) - 1279, 1280):
        s = next(iter(engine.predict(np.asarray(x[i:i + 1280], np.int16)).values()))
        t = (i + 1280) / RATE
        if s >= threshold:
            run, best = run + 1, max(best, s)
            if run == patience and t > cool:
                hits.append((round(t, 2), round(best, 3)))
                cool = t + 2.0
        else:
            run, best = 0, 0.0
    return hits


def match_hits(hits: list[tuple[float, float]], expected: list[float], tol: float = 1.5) -> tuple[int, int]:
    """(true hits, false hits): a hit within `tol` s of an expected wake-word end counts once."""
    used, true = set(), 0
    for t, _ in hits:
        k = next((k for k, e in enumerate(expected) if k not in used and abs(t - e) <= tol), None)
        if k is None:
            continue
        used.add(k)
        true += 1
    return true, len(hits) - true


def transcribe_ok(wav: Path, cmd: str, expect: str) -> bool | None:
    try:
        r = subprocess.run(shlex.split(cmd.format(wav=str(wav))), capture_output=True, text=True, timeout=90)
    except Exception:                       # noqa: BLE001
        return None
    return expect.lower() in (r.stdout + r.stderr).lower()


def score_dir(out: Path, args) -> str:
    man = json.loads((out / "manifest.json").read_text())
    steps = {s["id"]: s for s in man["steps"]}
    caps = {k: read_capture(out / f"{k}.wav") for k in steps}
    res: dict = {"causality": {}, "linear": {}, "chain": {}, "wake": {}}
    lines = [f"# Flex bench report: {out.name}", "",
             f"Board: {man['info'].get('fw')}, XVF3800 {man['info'].get('xvf_version')}, I2S "
             f"{man['info'].get('i2s_rate')} Hz. Levels: night {man['levels']['night']} dBFS, "
             f"TTS {man['levels']['tts']} dBFS (RMS of what the XIAO plays). Music: {man['music']}. "
             f"AUDIO_MGR_SYS_DELAY {man['sys_delay']}.", ""]

    # causality
    lines += ["## 1. Causality (mic against the reference; want 0 < lag <= 40 samples)", ""]
    for k, st in steps.items():
        if not k.startswith("causality"):
            continue
        q, p = windows(st)
        lag, peak = delay_samples(caps[k][p, 0], caps[k][p, 1])
        ok = 0 < lag <= 40
        res["causality"][k] = {"lag": lag, "peak": round(peak, 3), "pass": ok}
        lines.append(f"- {k}: mic lags the reference by **{lag}** samples ({lag / 16:.1f} ms), peak {peak:.2f}: "
                     f"{'pass' if ok else 'FAIL'}")
    lags = [v["lag"] for v in res["causality"].values()]
    if lags and not all(0 < x <= 40 for x in lags):
        # + on SYS_DELAY delays the reference, which shortens the lag; aim the smallest lag at 10 samples.
        suggest = man["sys_delay"] + (min(lags) - 10)
        lines.append(f"- Suggestion: AUDIO_MGR_SYS_DELAY {suggest} (now {man['sys_delay']}), then run "
                     f"`suite --only causality,linear --sys-delay {suggest}`.")
    lines.append("")

    # linear AEC
    lines += ["## 2. Linear AEC on mic 0 (ERLE; pass >= 20 dB, marginal 10-20, fail < 10)", ""]
    for k, st in steps.items():
        if not k.startswith("linear"):
            continue
        q, p = windows(st)
        e = erle(caps[k][:, 0], caps[k][:, 1], q, p)
        e["track"] = erle_track(caps[k][:, 0], caps[k][:, 1], q.stop, p.stop)
        e["converged"] = st.get("aec_converged")
        res["linear"][k] = e
        mark = "pass" if e["erle_db"] >= 20 else "marginal" if e["erle_db"] >= 10 else "FAIL"
        lines.append(f"- {k}: ERLE **{'>= ' if e['at_floor'] else ''}{e['erle_db']} dB** ({mark}); echo in "
                     f"{e['echo_in_dbfs']} dBFS, residual {e['residual_dbfs']}, floor {e['floor_dbfs']}; "
                     f"converged flag {e['converged']}; by second {e['track']}")
    lines.append("")

    # full chain, on vs off
    lines += ["## 3. Processed outputs, AEC on against off (echo suppression; pass >= 25 dB on the ASR channel)", ""]
    for lvl in ("night", "tts"):
        on, off = steps.get(f"chain-music-{lvl}-on"), steps.get(f"chain-music-{lvl}-off")
        if not on or not off:
            continue
        q, p = windows(on)
        for ch, name in ((0, "comms (left)"), (1, "ASR (right)")):
            # Each with its quiet floor taken off; a residual down at the floor gives a lower bound.
            floor_on, floor_off = power(caps[on["id"]][q, ch]), power(caps[off["id"]][q, ch])
            p_on = power(caps[on["id"]][p, ch])
            p_off = power(caps[off["id"]][p, ch])
            sup = db(p_off - floor_off) - db(max(p_on - floor_on, 0.26 * floor_on))
            above = db(p_on) - db(floor_on)
            res["chain"][f"{lvl}-{ch}"] = {"suppression_db": round(sup, 1), "residual_above_floor_db": round(above, 1)}
            mark = "" if ch == 0 else (" pass" if sup >= 25 else " FAIL")
            lines.append(f"- music at {lvl} level, {name}: **{sup:.1f} dB** less echo with AEC on;{mark} residual "
                         f"{above:.1f} dB above the quiet floor")
    lines.append("")

    # wake word and speech
    lines += ["## 4. Wake word (hey_jarvis, as the laptop client scores it) and speech", ""]
    talker = man.get("talker")
    engine = None
    try:
        from homespeak.voice.laptop.wakeword import OnnxWakeEngine
        engine = OnnxWakeEngine("hey_jarvis")
    except Exception as e:                  # noqa: BLE001
        lines.append(f"(wake word not scored: {e}. Install Homespeak's laptop extra and score again.)")
    seg_dir = out / "segments"
    if engine is not None:
        for k, st in steps.items():
            if not (k.startswith("wake") or k.startswith("false")):
                continue
            expected = []
            if st.get("talker") and talker:
                at = st.get("talker_at") if st.get("talker_at") is not None else talker["offset"]
                expected = [at + s + talker["wake_end"] for s in talker["starts"]]
            row = {}
            for ch, name in ((1, "asr"), (0, "comms")):
                hits = wake_hits(caps[k][:, ch], engine)
                true, false = match_hits(hits, expected) if expected else (0, len(hits))
                row[name] = {"hits": hits, "true": true, "false": false, "expected": len(expected)}
            res["wake"][k] = row
            a, c = row["asr"], row["comms"]
            lines.append(f"- {k}: ASR channel **{a['true']}/{a['expected']}** wakes, {a['false']} false; comms "
                         f"channel {c['true']}/{c['expected']}, {c['false']} false")
            # speech: the comms channel from each true wake on, for a recogniser
            if expected and args.transcribe_cmd:
                seg_dir.mkdir(exist_ok=True)
                heard = 0
                for i, (t, _) in enumerate(a["hits"]):
                    s = int(max(0, t - 0.1) * RATE)
                    seg = out / "segments" / f"{k}-{i}.wav"
                    write_wav(seg, caps[k][s:s + int(3.2 * RATE), 0])
                    heard += bool(transcribe_ok(seg, args.transcribe_cmd, talker["expect"]))
                row["speech_heard"] = heard
                lines.append(f"  - speech: \"{talker['expect']}\" heard in {heard} of {len(a['hits'])} segments")
    lines += ["", "## Verdict", ""]
    lines += verdict(res)
    (out / "scores.json").write_text(json.dumps(res, indent=1))
    report = "\n".join(lines) + "\n"
    (out / "report.md").write_text(report)
    return report


def verdict(res: dict) -> list[str]:
    """The pass marks of docs/flex-bench-test.md, one line each."""
    out = []

    def line(name: str, ok: bool | None, detail: str) -> None:
        out.append(f"- {'PASS' if ok else 'not run' if ok is None else 'FAIL'}: {name} ({detail})")

    lags = [v["lag"] for v in res["causality"].values()]
    line("causal, all four mics", all(0 < x <= 40 for x in lags) if lags else None, f"lags {lags}")
    lin = res["linear"].get("linear-pink-night")
    line("linear AEC >= 20 dB, pink at night level", lin["erle_db"] >= 20 if lin else None,
         f"{lin['erle_db']} dB" if lin else "-")
    ch = res["chain"].get("night-1")
    line("echo suppression >= 25 dB on the ASR channel, music at night level",
         ch["suppression_db"] >= 25 if ch else None, f"{ch['suppression_db']} dB" if ch else "-")
    w = res["wake"]

    def wk(k: str, need: int) -> tuple[bool | None, str]:
        if k not in w:
            return None, "-"
        a = w[k]["asr"]
        return a["true"] >= need and a["false"] == 0, f"{a['true']}/{a['expected']}, {a['false']} false"

    for k, need, name in (("wake-music-night-on", 5, "wake word over music at night level, >= 5 of 6"),
                          ("wake-music-tts-on", 5, "wake word over music at TTS level, >= 5 of 6"),
                          ("wake-speech-tts-on", 4, "wake word over the assistant's own speech, >= 4 of 6")):
        ok, d = wk(k, need)
        line(name, ok, d)
    f = w.get("false-music-tts-on")
    line("no false wakes in 40 s of music at TTS level", f["asr"]["false"] == 0 if f else None,
         f"{f['asr']['false']} false" if f else "-")
    sp = w.get("wake-music-night-on", {}).get("speech_heard")
    line("the question understood over music at night level, >= 4 of 6", sp >= 4 if sp is not None else None,
         f"{sp}" if sp is not None else "no --transcribe-cmd")
    return out


def cmd_score(args) -> None:
    print(score_dir(Path(args.dir), args))


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("info", help="the board and the XVF3800's routing")
    p.add_argument("--port", required=True)
    p.set_defaults(fn=cmd_info)
    p = sub.add_parser("levels", help="play pink noise at a few levels, to pick night and TTS levels")
    p.add_argument("--port", required=True)
    p.add_argument("--dbfs", type=float, nargs="+", default=[-36, -30, -24, -18])
    p.set_defaults(fn=cmd_levels)
    p = sub.add_parser("talker", help="play the talker once here, to set this computer's volume")
    p.add_argument("--device", default=None)
    p.set_defaults(fn=cmd_talker)
    p = sub.add_parser("xvf", help="read, or write then read, one XVF3800 parameter (not saved to its flash)")
    p.add_argument("--port", required=True)
    p.add_argument("name", choices=sorted(PARAMS))
    p.add_argument("values", nargs="*")
    p.set_defaults(fn=cmd_xvf)
    for name in ("suite", "score"):
        p = sub.add_parser(name, help="run the whole test and score it" if name == "suite" else "score a run again")
        if name == "suite":
            p.add_argument("--port", required=True)
            p.add_argument("--out", required=True)
            p.add_argument("--night", type=float, default=-30, help="night (sleep-sound) level, dBFS RMS")
            p.add_argument("--tts", type=float, default=-20, help="spoken-answer level, dBFS RMS")
            p.add_argument("--music", help="a WAV to play as music (default: a synthetic one)")
            p.add_argument("--no-talker", action="store_true", help="a person says the wake word instead")
            p.add_argument("--talker-device", default=None, help="sounddevice output for the talker")
            p.add_argument("--talker-offset", type=float, default=3.0, help="seconds into a run the talker starts")
            p.add_argument("--sys-delay", type=int, default=None, help="set AUDIO_MGR_SYS_DELAY for this run")
            p.add_argument("--only", help="comma-separated step id prefixes, e.g. causality,linear")
            p.set_defaults(fn=cmd_suite)
        else:
            p.add_argument("dir")
            p.set_defaults(fn=cmd_score)
        p.add_argument("--transcribe-cmd", help="a command run on each speech segment, {wav} for its path; "
                                                "the segment counts if its output contains the expected word")
    args = ap.parse_args()
    args.fn(args)


if __name__ == "__main__":
    main()
