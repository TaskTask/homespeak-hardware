# tools/flexbench

The reSpeaker Flex XVF3800 bench test: a XIAO ESP32-S3 firmware (`firmware/`, PlatformIO env `flex-bench`) and the
host script that drives it over USB serial and scores the echo cancellation (`flexbench.py`). The procedure and the
pass marks are in [docs/flex-bench-test.md](../../docs/flex-bench-test.md).

    pio run -e flex-bench                    # build; add -t upload --upload-port <port> to flash
    python3 -m pytest tools/flexbench        # the scoring, against a fake board (numpy, pytest)
