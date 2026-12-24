#!/bin/sh
# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
# Builds the Linux app (env linux-rpi) in the Debian 12 container, for this machine's architecture:
#   tools/linux/build.sh            -> .pio/build/linux-rpi/program
set -e
cd "$(dirname "$0")/../.."
mkdir -p "${HOMESPEAK_PIO_CACHE:-$HOME/.cache/homespeak-screen-pio}"
docker build -q -t homespeak-screen-build tools/linux >/dev/null
exec docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -e PLATFORMIO_CORE_DIR=/tmp/pio-core \
  -v "$PWD:/src" -v "${HOMESPEAK_PIO_CACHE:-$HOME/.cache/homespeak-screen-pio}:/tmp/pio-core" -w /src homespeak-screen-build pio run -e linux-rpi "$@"
