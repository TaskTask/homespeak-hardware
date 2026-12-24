# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
# The Linux app's build environment (docs/linux.md): Debian 12 (bookworm), the Raspberry Pi OS it runs on, so the
# program links against the same C library and OpenSSL. CI builds it for arm64 on an arm64 runner; on a PC it builds
# for amd64, for the tests and a headless run.
FROM debian:bookworm
RUN apt-get update && apt-get install -y --no-install-recommends \
      g++ git python3 python3-venv ca-certificates libssl-dev libdrm-dev libavahi-client-dev zlib1g-dev \
    && rm -rf /var/lib/apt/lists/*
RUN python3 -m venv /opt/pio && /opt/pio/bin/pip install --no-cache-dir platformio==6.1.19
ENV PATH=/opt/pio/bin:$PATH
RUN git config --system --add safe.directory '*'
