# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""project_3mf_7b.py: the two-filament 3MF fix-up (no slicer needed)."""
import io
import json
import os
import sys
import zipfile

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import project_3mf_7b as p  # noqa: E402


def _cfg():
    # as OrcaSlicer 2.4.2's CLI writes it: two filaments named, most per-filament arrays one long
    return {"filament_settings_id": ["PETG", "PLA"], "filament_type": ["PETG", "PLA"],
            "filament_colour": ["#F2754E"], "default_filament_colour": [""], "nozzle_temperature": ["255", "220"],
            "filament_cooling_moves": ["4"], "pressure_advance": ["0.02"], "idle_temperature": ["0"],
            "filament_map_mode": "Manual", "nozzle_diameter": ["0.4"], "retraction_length": ["0.8"],
            "support_filament": "1", "support_interface_filament": "2"}


def test_presets_load_and_are_two():
    presets = [json.load(open(f)) for f in p.FILAMENTS]
    assert [x["filament_type"][0] for x in presets] == ["PETG", "PLA"]
    assert len(set(p.COLOURS)) == 2


def test_fix_config_pads_per_filament_arrays_only():
    presets = [{"pressure_advance": ["0.03"]}, {"pressure_advance": ["0.04"]}]
    cfg = _cfg()
    assert p.bad_arrays(cfg, presets)
    p.fix_config(cfg, presets, ["#111111", "#EEEEEE"])
    assert p.bad_arrays(cfg, presets) == {}
    assert cfg["filament_colour"] == ["#111111", "#EEEEEE"]
    assert cfg["pressure_advance"] == ["0.03", "0.04"]          # from each filament's preset
    assert cfg["filament_cooling_moves"] == ["4", "4"]          # not in the presets: the one value, twice
    assert cfg["nozzle_diameter"] == ["0.4"] and cfg["retraction_length"] == ["0.8"]   # per nozzle: one


def _zip(cfg, ms):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w") as z:
        z.writestr("Metadata/project_settings.config", json.dumps(cfg))
        z.writestr("Metadata/model_settings.config", ms)
    return b


def test_fix_and_check_project(tmp_path):
    presets = [{}, {}]
    ms = '<plate>\n    <metadata key="filament_map_mode" value="Auto For Flush"/>\n  </plate>'
    src = tmp_path / "raw.3mf"
    src.write_bytes(_zip(_cfg(), ms).getvalue())
    assert p.check_project(str(src), presets)                  # the CLI's file fails the read-back
    dst = tmp_path / "fixed.3mf"
    p.fix_project(str(src), str(dst), presets)
    assert p.check_project(str(dst), presets) == []
    with zipfile.ZipFile(dst) as z:
        assert 'key="filament_maps" value="1 1"' in z.read("Metadata/model_settings.config").decode()
