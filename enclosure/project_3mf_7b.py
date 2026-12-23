# Copyright (c) 2026 TaskTask LLC
# SPDX-License-Identifier: MIT
"""Write the 7B bezel's and fit-check frame's two-filament 3MF projects (PETG in AMS slot 1, PLA support interface in
slot 2), and the back cover's one-filament project (PETG, back face down, brim, no supports), with OrcaSlicer's CLI,
and fix up what the CLI leaves out.

    cd enclosure
    python enclosure.py --7b                     # the STLs, into out/
    python project_3mf_7b.py [OUT_DIR]           # out/nightstand_7b_{bezel,fitcheck,back}.3mf

The settings are in slicer/ (docs/slab-7b.md, "The bezel: face down on the smooth plate"). OrcaSlicer 2.4.2's CLI
writes the project with the plate's filament map on "Auto For Flush" and with most per-filament arrays one entry long
(filament_colour among them), so a slicer opening it drops filament 2 and shows one material. fix_project() sets the
plate's map to manual (both filaments on the one nozzle) and pads every per-filament array to one entry per filament,
taking each value from that filament's preset where it has one; check_project() reads a 3MF back and fails if any
per-filament array is the wrong length.
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SLICER = os.path.join(HERE, "slicer")
MACHINE = os.path.join(SLICER, "a1_0.4_machine.json")
PROCESS = os.path.join(SLICER, "7b_bezel_facedown_process.json")
FILAMENTS = [os.path.join(SLICER, "elegoo_petg_rapid_a1.json"), os.path.join(SLICER, "bambu_pla_basic_a1.json")]
COLOURS = ["#262626", "#E8E8E8"]                 # slot 1 PETG (black), slot 2 PLA (white): distinct in the preview
BACK_PROCESS = os.path.join(SLICER, "7b_back_process.json")
# part -> (process, filament presets, colours)
PARTS = {"nightstand_7b_bezel": (PROCESS, FILAMENTS, COLOURS),
         "nightstand_7b_fitcheck": (PROCESS, FILAMENTS, COLOURS),
         "nightstand_7b_back": (BACK_PROCESS, FILAMENTS[:1], COLOURS[:1])}

# per-filament settings whose names don't start with "filament_" (a filament preset may carry them)
FILAMENT_KEYS = {
    "activate_air_filtration_during_print", "activate_air_filtration_on_completion", "activate_chamber_temp_control",
    "adaptive_pressure_advance", "adaptive_pressure_advance_bridges", "adaptive_pressure_advance_model",
    "adaptive_pressure_advance_overhangs", "chamber_minimal_temperature", "default_filament_colour",
    "dont_slow_down_outer_wall", "enable_overhang_bridge_fan", "enable_pressure_advance", "first_x_layer_fan_speed",
    "idle_temperature", "internal_bridge_fan_speed", "ironing_fan_speed", "pressure_advance",
    "support_material_interface_fan_speed", "textured_cool_plate_temp", "textured_cool_plate_temp_initial_layer"}
# arrays named filament_* that aren't one entry per filament
NOT_PER_FILAMENT = {"filament_map_mode"}


def per_filament_keys(cfg, presets):
    keys = set(FILAMENT_KEYS)
    for p in presets:
        keys |= {k for k, v in p.items() if isinstance(v, list)}
    keys |= {k for k in cfg if k.startswith("filament_")}
    return {k for k in keys - NOT_PER_FILAMENT if isinstance(cfg.get(k), list)}


def fix_config(cfg, presets, colours):
    """Pad every per-filament array in a project config to len(presets) entries (in place); returns the keys changed."""
    n = len(presets)
    changed = []
    for k in sorted(per_filament_keys(cfg, presets)):
        v = cfg[k]
        if k == "filament_colour":
            new = list(colours)
        elif k == "default_filament_colour":
            new = [""] * n
        elif len(v) == n:
            continue
        elif len(v) == 1:
            new = []
            for p in presets:
                pv = p.get(k)
                new.append(pv[0] if isinstance(pv, list) and pv else v[0])
        else:
            raise ValueError(f"{k}: {len(v)} entries for {n} filaments")
        if new != v:
            cfg[k] = new
            changed.append(k)
    return changed


def bad_arrays(cfg, presets):
    """Per-filament arrays whose length isn't the number of filaments in filament_settings_id."""
    n = len(cfg["filament_settings_id"])
    return {k: len(cfg[k]) for k in per_filament_keys(cfg, presets) if len(cfg[k]) != n}


def fix_project(src, dst, presets, colours=COLOURS):
    with zipfile.ZipFile(src) as zi:
        items = [(i, zi.read(i.filename)) for i in zi.infolist()]
    out = []
    for info, data in items:
        if info.filename == "Metadata/project_settings.config":
            cfg = json.loads(data)
            fix_config(cfg, presets, colours)
            data = json.dumps(cfg, indent=4).encode()
        elif info.filename == "Metadata/model_settings.config":
            s = data.decode()
            s = re.sub(r'<metadata key="filament_map_mode" value="[^"]*"/>',
                       '<metadata key="filament_map_mode" value="Manual"/>', s)
            if 'key="filament_maps"' not in s:
                s = s.replace('<metadata key="filament_map_mode" value="Manual"/>',
                              '<metadata key="filament_map_mode" value="Manual"/>\n    <metadata key="filament_maps" '
                              'value="%s"/>' % " ".join(["1"] * len(presets)))
            data = s.encode()
        out.append((info, data))
    with zipfile.ZipFile(dst, "w", zipfile.ZIP_DEFLATED) as zo:
        for info, data in out:
            zo.writestr(info.filename, data)


def check_project(path, presets):
    """Read a 3MF back: every per-filament array has one entry per filament, distinct colours, a manual map, and (with
    two filaments) PETG support base and PLA interface."""
    with zipfile.ZipFile(path) as z:
        cfg = json.loads(z.read("Metadata/project_settings.config"))
        ms = z.read("Metadata/model_settings.config").decode()
    n = len(presets)
    problems = []
    if len(cfg["filament_settings_id"]) != n:
        problems.append(f"filament_settings_id has {len(cfg['filament_settings_id'])}")
    problems += [f"{k} has {m}" for k, m in sorted(bad_arrays(cfg, presets).items())]
    if len(set(cfg["filament_colour"])) != n:
        problems.append(f"filament_colour not distinct: {cfg['filament_colour']}")
    if 'key="filament_map_mode" value="Manual"' not in ms or 'key="filament_maps"' not in ms:
        problems.append("plate filament map not manual")
    if n == 2 and (str(cfg.get("support_interface_filament")) != "2" or str(cfg.get("support_filament")) != "1"):
        problems.append("support filaments not 1 (base) / 2 (interface)")
    return problems


def export(stl, out_3mf, process=PROCESS, filaments=FILAMENTS, colours=COLOURS):
    with tempfile.TemporaryDirectory() as td:
        raw = os.path.join(td, "raw.3mf")
        cmd = ["orca-slicer", "--load-settings", f"{MACHINE};{process}", "--load-filaments", ";".join(filaments),
               "--allow-mix-temp", "--arrange", "1", "--orient", "0", "--export-3mf", raw, stl]
        if not os.environ.get("DISPLAY") and shutil.which("xvfb-run"):
            cmd = ["xvfb-run", "-a"] + cmd
        subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        presets = [json.load(open(f)) for f in filaments]
        fix_project(raw, out_3mf, presets, colours)
    return presets


def main():
    out_dir = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "out")
    ok = True
    for name, (process, filaments, colours) in PARTS.items():
        dst = os.path.join(out_dir, name + ".3mf")
        presets = export(os.path.join(out_dir, name + ".stl"), dst, process, filaments, colours)
        problems = check_project(dst, presets)
        print(dst, "ok" if not problems else problems)
        ok &= not problems
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
