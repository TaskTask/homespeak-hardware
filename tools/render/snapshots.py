#!/usr/bin/env python3
# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Draw every page type for every board with the firmware's UI code and compare with test/snapshots.

    python3 tools/render/snapshots.py            # check: fails on a changed page or a new lint problem
    python3 tools/render/snapshots.py --update   # accept the current drawings as the new snapshots
    python3 tools/render/snapshots.py --web      # the same check with the browser build (tools/web/build.sh first)

For each board this builds its native-render env, draws tools/render/pages.txt (every page type, from
captured add-on payloads), tools/render/boot.txt (the boot and setup screens) and tools/render/takeovers.txt (the
built-in takeovers over each other and the chip band, from the voice server's messages), and compares each page with test/snapshots/<board>/<page>.png. It also fails
on text that does not show in full (the render program's lint: cut off, off screen, or covered), unless
the problem is listed in test/snapshots/known-lint.txt. Needs PlatformIO, a host C++ compiler and Pillow.
With --web it draws with the browser build in Node instead (tools/web/render.mjs), which must match the
same snapshots pixel for pixel: the editor preview is then what the panel draws.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[2]
BOARDS = {  # board name (core/screen.h kBoardName) -> PlatformIO env
    "sunton-4.3": "native-render-sunton",
    "crowpanel-7": "native-render",
    "waveshare-7b": "native-render-7b",
}
SNAPSHOTS = ROOT / "test" / "snapshots"
KNOWN_LINT = SNAPSHOTS / "known-lint.txt"


DESKTOP_ONLY = ("tools/render/boot.txt", "tools/render/takeovers.txt", "tools/render/greeting.txt")


def desktop_only():
    """The shots of the scripts the browser build does not draw (DESKTOP_ONLY)."""
    return {Path(line[6:].strip()).with_suffix(".png").name for script in DESKTOP_ONLY
            for line in (ROOT / script).read_text().splitlines() if line.startswith("@shot ")}


def known_lint():
    if not KNOWN_LINT.exists():
        return set()
    return {line.strip() for line in KNOWN_LINT.read_text().splitlines() if line.strip() and not line.startswith("#")}


def render(board, env, out_dir, web=False):
    if web:
        if not (ROOT / "tools" / "web" / "dist" / "nightstand-ui.js").exists():
            sys.exit("no browser build: run tools/web/build.sh first")
        command = ["node", "tools/web/render.mjs", board, "tools/render/pages.txt", str(out_dir)]
        commands = [command]
    else:
        subprocess.run(["pio", "run", "-s", "-e", env], cwd=ROOT, check=True)
        program = str(ROOT / ".pio" / "build" / env / "program")
        # The firmware's own screens (boot, setup, the voice built-ins) only on the desktop: the browser build shows
        # the add-on's pages.
        commands = [[program, script, str(out_dir)] for script in ("tools/render/pages.txt", *DESKTOP_ONLY)]
    stdout = ""
    for command in commands:
        proc = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
        if proc.returncode != 0:
            sys.exit(f"{board}: render failed ({proc.returncode})\n{proc.stdout}{proc.stderr}")
        stdout += proc.stdout
    lint = []
    for line in stdout.splitlines():
        if line.startswith("lint: "):
            path, _, problem = line[len("lint: "):].partition(": ")
            lint.append(f"{board} {Path(path).stem}: {problem}")
    shots = []
    for ppm in sorted(out_dir.glob("*.ppm")):
        png = ppm.with_suffix(".png")
        Image.open(ppm).save(png, optimize=True)
        ppm.unlink()
        shots.append(png)
    return shots, lint


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--update", action="store_true", help="write the drawings as the new snapshots")
    parser.add_argument("--web", action="store_true", help="draw with the browser build in Node")
    parser.add_argument("--board", choices=sorted(BOARDS), action="append", help="only this board (repeatable)")
    args = parser.parse_args()
    if args.web and args.update:
        parser.error("--update takes the desktop render; check the browser build against it without --update")
    failures = []
    allowed = known_lint()
    seen_lint = set()
    for board in args.board or BOARDS:
        with tempfile.TemporaryDirectory() as tmp:
            shots, lint = render(board, BOARDS[board], Path(tmp), args.web)
            seen_lint.update(lint)
            failures.extend(f"lint: {p}" for p in lint if p not in allowed)
            target = SNAPSHOTS / board
            target.mkdir(parents=True, exist_ok=True)
            names = {shot.name for shot in shots}
            for shot in shots:
                golden = target / shot.name
                if args.update:
                    shutil.move(str(shot), golden)
                    continue
                if not golden.exists():
                    failures.append(f"{board}/{shot.name}: no snapshot (run with --update)")
                    continue
                a, b = Image.open(golden).convert("RGB"), Image.open(shot).convert("RGB")
                if a.size != b.size or ImageChops.difference(a, b).getbbox() is not None:
                    keep = SNAPSHOTS / "failed" / board
                    keep.mkdir(parents=True, exist_ok=True)
                    shutil.move(str(shot), keep / shot.name)
                    failures.append(f"{board}/{shot.name}: differs from the snapshot (new drawing in "
                                    f"{(keep / shot.name).relative_to(ROOT)})")
            for stale in sorted(p.name for p in target.glob("*.png")):
                if stale not in names and not (args.web and stale in desktop_only()):
                    if args.update:
                        (target / stale).unlink()
                    else:
                        failures.append(f"{board}/{stale}: snapshot for a page pages.txt no longer draws")
        print(f"{board}: {len(shots)} pages")
    for gone in sorted(allowed - seen_lint):
        if not args.board:
            print(f"note: known lint problem no longer seen, remove it from known-lint.txt: {gone}")
    if failures:
        print("\n".join(failures))
        sys.exit(1)
    print("snapshots match" if not args.update else "snapshots updated")


if __name__ == "__main__":
    main()
