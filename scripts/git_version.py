# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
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
