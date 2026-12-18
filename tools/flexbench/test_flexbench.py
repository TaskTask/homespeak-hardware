"""Tests for flexbench.py: the scoring maths on synthetic signals, and the whole suite against a fake board that
speaks the firmware's serial protocol. Run: python3 -m pytest tools/flexbench (numpy and pytest; the wake-word test
also needs Homespeak's laptop extra and is skipped without it)."""
from __future__ import annotations

import json
import sys
import zlib
from argparse import Namespace
from pathlib import Path

import numpy as np
import pytest

sys.path.insert(0, str(Path(__file__).parent))
import flexbench as fb  # noqa: E402

RATE = fb.RATE


def test_params_round_trip():
    assert fb.decode("AUDIO_MGR_OP_L", fb.encode("AUDIO_MGR_OP_L", [7, 3])) == [7, 3]
    assert fb.decode("AUDIO_MGR_SYS_DELAY", fb.encode("AUDIO_MGR_SYS_DELAY", [-32])) == [-32]
    assert fb.encode("AUDIO_MGR_SYS_DELAY", [-32]).hex() == "e0ffffff"
    assert fb.decode("AEC_ASROUTGAIN", fb.encode("AEC_ASROUTGAIN", [1.5])) == [1.5]
    with pytest.raises(ValueError):
        fb.encode("AUDIO_MGR_OP_L", [7])


def test_routes_follow_the_xmos_mux():
    assert fb.route("causality", 2)["AUDIO_MGR_OP_L"] == [3, 2]     # amplified mic 2, with system delay
    assert fb.route("causality")["AUDIO_MGR_OP_R"] == [5, 0]        # reference, with system delay
    assert fb.route("linear")["AEC_ASROUTONOFF"] == [0]             # category 7 = residuals
    assert fb.route("product")["AUDIO_MGR_OP_R"] == [7, 3]          # ASR beam
    assert fb.route("product")["AEC_ASROUTONOFF"] == [1]


def noise(n, seed=0, scale=3000):
    return (np.random.default_rng(seed).standard_normal(n) * scale).astype(np.int16)


@pytest.mark.parametrize("lag", [25, 3, -12])
def test_delay_samples(lag):
    ref = noise(RATE * 2).astype(np.float64)
    mic = np.roll(ref, lag) * 0.3 + noise(RATE * 2, seed=1, scale=200)
    got, peak = fb.delay_samples(mic, ref)
    assert got == lag
    assert peak > 0.5


def test_erle_measures_the_drop_and_flags_the_floor():
    n = RATE * 10
    floor = noise(n, seed=3, scale=10).astype(np.float64)
    echo = np.concatenate([np.zeros(RATE * 2), noise(n - RATE * 2, seed=4, scale=3000)])
    quiet, play = slice(0, RATE * 2), slice(RATE * 5, n)
    e = fb.erle(echo * 0.01 + floor, echo + floor, quiet, play)       # 40 dB down, well above a 10-count floor
    assert 38 < e["erle_db"] < 42 and not e["at_floor"]
    e = fb.erle(floor, echo + floor, quiet, play)                      # nothing left: a lower bound
    assert e["at_floor"]


def test_match_hits():
    assert fb.match_hits([(4.1, .9), (9.6, .8), (12.0, .7)], [4.0, 9.5, 15.0]) == (2, 1)
    assert fb.match_hits([(4.1, .9), (4.2, .9)], [4.0]) == (1, 1)


def test_synth_music_and_talker():
    m = fb.synth_music(5)
    assert len(m) == 5 * RATE and np.max(np.abs(m)) <= 20000 and np.std(m) > 1000
    t = fb.talker_track()
    assert len(t.starts) == 6 and t.starts[0] == 0 and 5 < t.starts[1] < 6
    assert len(t.pcm) == pytest.approx(6 * t.starts[1] * RATE, abs=2)


# --------------------------------------------------------------------------------------- a fake board
class FakeSerial:
    """The firmware's side of the protocol: echo = played x 0.3, 20 samples late, into the mic; the residual is the
    echo x 0.01 (40 dB of ERLE) plus a small floor."""

    def __init__(self):
        self.out = bytearray()
        self.inbuf = bytearray()
        self.timeout = 1
        self.xvf = {}
        self.upload_left = 0
        self.upload = b""
        self.cap = b""
        self.writes = []

    def reset_input_buffer(self):
        self.out.clear()

    def _say(self, s):
        self.out += (s + "\n").encode()

    def write(self, data):
        if self.upload_left:
            self.upload += data
            self.upload_left -= len(data)
            self._say(f"K {len(self.upload)}")
            if not self.upload_left:
                self._say('OK {"samples":%d,"rms_dbfs":-20.0}' % (len(self.upload) // 2))
            return len(data)
        self.inbuf += data
        while b"\n" in self.inbuf:
            line, _, rest = self.inbuf.partition(b"\n")
            self.inbuf = bytearray(rest)
            self._line(line.decode())
        return len(data)

    def _line(self, line):
        w = line.split()
        if w[0] == "info":
            self._say('OK {"fw":"fake","i2s_ok":true,"i2s_rate":48000,"xvf_version":"1.0.4"}')
        elif w[:2] == ["xvf", "r"]:
            key = (int(w[2]), int(w[3]))
            n = int(w[4])
            self._say('OK {"status":0,"hex":"%s"}' % self.xvf.get(key, "00" * n))
        elif w[:2] == ["xvf", "w"]:
            self.xvf[(int(w[2]), int(w[3]))] = w[4]
            self.writes.append((int(w[2]), int(w[3]), w[4]))
            self._say('OK {"status":0}')
        elif w[0] == "upload":
            self.upload_left, self.upload = int(w[1]), b""
            self._say("READY")
        elif w[0] == "run":
            src, lvl, secs, lead, tail = w[1], float(w[2]), float(w[3]), int(w[4]), int(w[5])
            n = int(secs * RATE)
            ld, tl = lead * RATE // 1000, tail * RATE // 1000
            play = np.zeros(n)
            if src != "silence":
                sig = noise(n - ld - tl, seed=5).astype(np.float64)
                play[ld:n - tl] = sig / np.sqrt(np.mean(sig ** 2)) * 32767 * 10 ** (lvl / 20)
            echo = np.roll(play, 20) * 0.3
            floor = noise(n, seed=6, scale=5)
            bypass = self.xvf.get((33, 70), "00") == "01"
            resid = echo * (1 if bypass else 0.01) + floor
            mux_l = self.xvf.get((35, 15), "0800")[:2]
            if mux_l == "03":            # causality: the mic against the reference
                left, right = echo + floor, play
            elif mux_l == "07":          # linear: mic 0's residual against mic 0
                left, right = resid, echo + floor
            else:                        # product: comms and ASR, both after the AEC
                left, right = resid, resid
            cap = np.stack([left, right, play], axis=1)
            self.cap = np.clip(np.round(cap), -32768, 32767).astype("<i2").tobytes()
            self._say('OK {"frames":%d,"rate":16000,"rms_dbfs":[-50,-30,-20],"peak":[1,2,3]}' % n)
        elif w[0] == "dump":
            self._say('OK {"bytes":%d,"rate":16000,"channels":3,"crc32":%d}' % (len(self.cap), zlib.crc32(self.cap)))
            self.out += self.cap
        else:
            self._say('ERR {"error":"unknown command"}')

    def readline(self):
        i = self.out.find(b"\n")
        if i < 0:
            data, self.out = bytes(self.out), bytearray()
            return data
        data, self.out = bytes(self.out[:i + 1]), self.out[i + 1:]
        return data

    def read(self, n):
        data, self.out = bytes(self.out[:n]), self.out[n:]
        return data


@pytest.fixture
def fake(monkeypatch):
    ser = FakeSerial()

    def init(self, port):
        self.s = ser
    monkeypatch.setattr(fb.Board, "__init__", init)
    monkeypatch.setattr(fb, "wake_hits", lambda x, engine=None, **k: [])
    return ser


def test_board_protocol(fake):
    b = fb.Board("fake")
    b.set("AUDIO_MGR_SYS_DELAY", [-24])
    assert b.get("AUDIO_MGR_SYS_DELAY") == [-24]
    assert b.upload(np.arange(5000, dtype=np.int16))["samples"] == 5000
    b.run("white", -20, 1, 100, 100)
    cap = b.dump()
    assert cap.shape == (RATE, 3)


def test_suite_end_to_end_with_a_fake_board(fake, tmp_path):
    args = Namespace(port="fake", out=str(tmp_path), night=-30, tts=-20, music=None, no_talker=True,
                     talker_device=None, talker_offset=3.0, sys_delay=None, only=None, transcribe_cmd=None)
    fb.cmd_suite(args)
    man = json.loads((tmp_path / "manifest.json").read_text())
    assert len(man["steps"]) == len(fb.plan(args))
    scores = json.loads((tmp_path / "scores.json").read_text())
    assert all(v["lag"] == 20 for v in scores["causality"].values())
    assert all(38 < v["erle_db"] < 42 for v in scores["linear"].values())
    assert 38 < scores["chain"]["night-1"]["suppression_db"] < 42
    report = (tmp_path / "report.md").read_text()
    assert "PASS: causal, all four mics" in report
    assert "PASS: linear AEC" in report
    # what it changed is put back: the last writes restore the values read at the start (all zero on the fake)
    restored = {(r, c): h for r, c, h in fake.writes[-5:]}
    assert restored[(35, 26)] == "00000000" and restored[(33, 70)] == "00"


def test_wake_word_scoring_on_a_clean_talker():
    pytest.importorskip("onnxruntime")
    try:
        from homespeak.voice.laptop.wakeword import OnnxWakeEngine
        engine = OnnxWakeEngine("hey_jarvis")
    except Exception as e:  # noqa: BLE001
        pytest.skip(f"Homespeak's wake word isn't available: {e}")
    t = fb.talker_track()
    x = np.concatenate([np.zeros(3 * RATE, np.int16), t.pcm, np.zeros(RATE, np.int16)])
    hits = fb.wake_hits(x, engine)
    expected = [3 + s + t.wake_end for s in t.starts]
    assert fb.match_hits(hits, expected) == (6, 0)
