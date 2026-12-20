# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
# 1.0 parse cost on the ESP32 (32-bit std::string = 24 B, 15-char SSO), from a capture: python3 -I parsecost.py <capture.tsv> [fixture files]
import sys
def cost(payload):
    b = payload.encode()
    fields = payload.split("~")
    n = len(fields)
    cap = 1
    sv_allocs, sv_peak = 0, 0
    c = 0
    while c < n:
        newcap = max(1, c * 2) if c else 1
        sv_allocs += 1
        sv_peak = max(sv_peak, 8 * newcap + 8 * c)
        c = newcap
    longs = [len(f.encode()) for f in fields[1:] if len(f.encode()) > 15]
    allocs = 1 + sv_allocs + 1 + len(longs)
    peak = (len(b) + 1) + sv_peak + 24 * (n - 1) + sum(l + 1 for l in longs)
    return n, allocs, peak
rows = {}
for line in open(sys.argv[1], encoding="utf-8", newline="").read().split("\n"):
    p = line.split("\t")
    if len(p) < 5 or not p[1].endswith("CustomSend"): continue
    kw = p[4].split("~")[0]
    k = kw + ("#" + p[4].split("~")[1] if kw in ("sectionUpd", "trendUpd") else "")
    rows.setdefault(k, cost(p[4]))
for k, (n, a, pk) in sorted(rows.items()):
    print(f"{k}: fields={n} allocs~{a} transient_peak~{pk} B")
for name in sys.argv[2:]:
    for line in open(name, encoding="utf-8", newline="").read().split("\n"):
        if line.startswith("entityUpd~"):
            n, a, pk = cost(line); print(f"{name.split('/')[-1]} entityUpd: len={len(line.encode())} fields={n} allocs~{a} peak~{pk} B")
