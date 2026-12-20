"""blender_export_f3course.py: export a Blender scene as a Fura3DXPlus Tier B track (.F3DLC).

Model the road and walls, then add one Empty per gate, named GATE_0, GATE_1, ... (GATE_0 is the start /
finish line). The Empty's local +Y points the way the cars drive. Optional custom properties: `width`
(metres, default 16) on a gate, `laps` (default 3; 0 = point to point) on the scene.

  blender --background my_track.blend --python tools/blender_export_f3course.py -- my_track.F3DLC

Needs tools/pack_custom_course.py and Python 3 with numpy and Pillow (the F3_PYTHON variable names it).
"""
import json
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile

import bpy
from mathutils import Vector


def collect_gates():
    found = []
    for obj in bpy.context.scene.objects:
        m = re.fullmatch(r"GATE_(\d+)", obj.name, re.IGNORECASE)
        if obj.type == "EMPTY" and m:
            loc = obj.matrix_world.to_translation()
            fwd = obj.matrix_world.to_3x3() @ Vector((0.0, 1.0, 0.0))
            found.append((int(m.group(1)), {
                # Blender (X, Y, Z-up) -> game (X, Z-up -> Y, -Y -> Z), as blender_export_f3map.py
                "pos": [round(loc.x, 2), round(loc.z, 2), round(-loc.y, 2)],
                "yaw": round(math.degrees(math.atan2(fwd.x, -fwd.y)), 1),
                "width": float(obj.get("width", 16.0)),
            }))
    return [gate for _, gate in sorted(found, key=lambda g: g[0])]


def export_course(out):
    gates = collect_gates()
    if len(gates) < 2:
        raise SystemExit("Error: add at least two Empties named GATE_0, GATE_1, ...")
    python = os.environ.get("F3_PYTHON") or shutil.which("python3") or shutil.which("python")
    packer = os.path.join(os.path.dirname(os.path.abspath(__file__)), "pack_custom_course.py")
    with tempfile.TemporaryDirectory() as td:
        glb, route = os.path.join(td, "scene.glb"), os.path.join(td, "route.json")
        with open(route, "w", encoding="utf-8") as f:
            json.dump({"laps": int(bpy.context.scene.get("laps", 3)), "gates": gates}, f)
        bpy.ops.export_scene.gltf(filepath=glb, export_format="GLB", export_yup=True, export_apply=True)
        stem = os.path.splitext(os.path.basename(out))[0]
        pid = "".join(c if c.isalnum() or c in "_-" else "_" for c in stem.lower())
        subprocess.check_call([python, packer, glb, os.path.abspath(out), "--track", route, "--id", pid,
                               "--name", stem.replace("_", " ").title()])
    print(f"[Fura3DXPlus] Exported {out} with {len(gates)} gates.")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if not argv:
        raise SystemExit("usage: blender --background scene.blend --python blender_export_f3course.py -- out.F3DLC")
    export_course(argv[0])
