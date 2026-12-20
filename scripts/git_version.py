# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
import os
import subprocess

Import("env")


def detect_version():
    try:
        out = subprocess.check_output(
            ["git", "describe", "--tags", "--long", "--dirty", "--always"],
            stderr=subprocess.DEVNULL,
            text=True,
        ).strip()
        if out:
            return out
    except Exception:
        pass
    return "dev"


version = detect_version().replace('"', "")
# The OTA rollback test builds (platformio.ini nightstand-test-*) say so in their version, so a rollback from one
# reads as such in the boot report.
pioenv = env.subst("$PIOENV")
if "-test-" in pioenv:
    version += "+" + pioenv.split("-test-", 1)[1]
# A protocol-2-only build (NS_P2_ONLY, docs/pairing.md) says so too, so /info tells it from the default build.
if pioenv.endswith("-p2only"):
    version += "+p2only"
env.Append(BUILD_FLAGS=[f'-DNS_FIRMWARE_VERSION=\\"{version}\\"'])
# The CI run that built it, the manifest's `build` (scripts/fw_release.py): an update from Homespeak must be newer than
# this as well as newer than the last one written (board/ota.cpp), so a screen flashed over USB can't be offered an
# older signed release either. 0 for a local build.
run = os.environ.get("GITHUB_RUN_NUMBER", "")
env.Append(BUILD_FLAGS=[f"-DNS_FIRMWARE_BUILD={int(run) if run.isdigit() else 0}u"])
