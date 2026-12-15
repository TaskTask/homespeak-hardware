# tools/protocol2

Protocol 2 tools: the reference encoder, the replay harness, and the scripts behind the design's measurements.
The design and the wire format are in [docs/protocol-2.md](../../docs/protocol-2.md) (section 6 is the format the
firmware speaks). Standard library Python only; run with `python3 -I`.

| File | What it is |
|---|---|
| `p2enc.py` | The reference encoder: the CBOR subset, FNV-1a, every message kind, and a translator from 1.0 payloads to protocol 2 that keeps what a server keeps per screen (layouts the screen holds, the page shown, seq, the last value per slot field). The model for Homespeak's encoder. |
| `p2replay.py` | Replays a capture of 1.0 traffic (or `--synthetic`, made from the lab wall fixture) through `p2enc.py` and checks the bytes against the design's numbers. |
| `p2size.py`, `parsecost.py`, `memshim.c` | The design's size study, 1.0 parse-cost model and malloc counter (docs/protocol-2.md, appendix). |

## Golden fixtures

`test/fixtures/p2/*.p2` are the 1.0 fixtures (`test/fixtures/*.txt`, and the lab wall's pages from
`tools/render/lab-wall.txt`, split into `test/fixtures/p2/lab_*.txt`) encoded by `p2enc.py`. The native test
`test_p2_fixtures` feeds each through the firmware's 1.0 parser and its `.p2` through `P2Session`, and requires
the same page model, so the encoder and the firmware cannot drift apart. After changing either:

```sh
python3 -I tools/protocol2/p2enc.py fixtures          # rewrite test/fixtures/p2
python3 -I tools/protocol2/p2enc.py dump test/fixtures/p2/lab_servers.p2
pio test -e native-tests -f test_p2 -f test_p2_fixtures -f test_cbor
```

A `.p2` file is messages back to back, each after its length as 2 bytes big-endian.

## Replay

```sh
python3 -I tools/protocol2/p2replay.py --synthetic
python3 -I tools/protocol2/p2replay.py capture.tsv [--prime homelab_display=test/fixtures/p2/lab_servers.txt]
```

A capture is `mosquitto_sub -v -F '%U\t%t\t%l\t%r\t%p'` on `cmnd/<panel>/CustomSend`, read-only. It holds house
data, so it never goes in the repo. Exit status 1 means a check failed.

## Sanitizers

The CBOR reader and the session are fuzzed in `test_cbor` and `test_p2`. To run those under ASan and UBSan:

```sh
U=.pio/libdeps/native-tests/Unity/src
for t in cbor p2; do
  g++ -std=gnu++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc -I$U \
    -x c++ test/test_$t/test_main.cpp src/core/{cbor,p2,page_model,protocol,icons,clock_source,doorbell}.cpp \
    -x c $U/unity.c -o /tmp/asan_$t && /tmp/asan_$t
done
```
