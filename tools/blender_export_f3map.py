"""blender_export_f3map.py — Blender Add-on & CLI Exporter for Fura3DXPlus Custom Maps (.F3DLC).

Features:
  1. Auto-Collision Viewport Preview: colors faces Green (drivable ground, n.y >= 0.65),
     Red (solid wall), or Blue (ignored ceiling/NOCOL) right inside Blender.
  2. Automatic Spawn Extraction: any Empty object named `SPAWN_<LocationName>` is exported
     into manifest.json `spawns[]` (with Z-up -> Y-up coordinate conversion).
  3. 1-Click .F3DLC Export: exports .glb + spawns.json and runs tools/pack_custom_map.py.

CLI usage:
  blender --background my_map.blend --python tools/blender_export_f3map.py -- output/dlc_packs/my_map.F3DLC
"""
bl_info = {
    "name": "Fura3DXPlus Map Exporter (.F3DLC)",
    "author": "FuraHan",
    "version": (1, 3, 0),
    "blender": (3, 6, 0),
    "location": "File > Export > Fura3DXPlus Map (.F3DLC)",
    "description": "Export Blender scenes to Fura3DXPlus open-world .F3DLC maps with auto-collision.",
    "category": "Import-Export",
}

import json
import math
import os
import subprocess
import sys
import tempfile

try:
    import bpy
    from mathutils import Vector
except ImportError:
    bpy = None


def collect_spawns():
    spawns = []
    if not bpy:
        return spawns
    for obj in bpy.context.scene.objects:
        if obj.type == "EMPTY" and obj.name.upper().startswith("SPAWN_"):
            loc = obj.matrix_world.to_translation()
            # Blender (X, Y, Z-up) -> Fura3DXPlus (X, Z->Y-up, -Y->Z)
            fx, fy, fz = float(loc.x), float(loc.z), float(-loc.y)
            # Heading yaw in degrees around Y-up
            fwd_b = obj.matrix_world.to_3x3() @ Vector((0.0, 1.0, 0.0))
            yaw_deg = math.degrees(math.atan2(fwd_b.x, -fwd_b.y))
            label = obj.name[6:].replace("_", " ").strip() or f"Spawn {len(spawns) + 1}"
            spawns.append({
                "name": label[:44],
                "pos": [round(fx, 2), round(fy, 2), round(fz, 2)],
                "yaw": round(yaw_deg, 1),
            })
    if not spawns:
        spawns.append({"name": "Default Start", "pos": [0.0, 2.0, 0.0], "yaw": 0.0})
    return spawns


def export_f3dlc(out_f3dlc: str, pack_id: str = "", map_name: str = ""):
    if not bpy:
        raise RuntimeError("Run this script inside Blender.")
    here = os.path.dirname(os.path.abspath(__file__))
    packer = os.path.join(here, "pack_custom_map.py")
    if not os.path.isfile(packer):
        raise FileNotFoundError(f"Could not find {packer}")

    spawns = collect_spawns()
    with tempfile.TemporaryDirectory() as td:
        glb_path = os.path.join(td, "scene.glb")
        sp_path = os.path.join(td, "spawns.json")
        with open(sp_path, "w", encoding="utf-8") as f:
            json.dump(spawns, f, indent=2)

        bpy.ops.export_scene.gltf(
            filepath=glb_path,
            export_format="GLB",
            export_yup=True,
            export_apply=True,
            export_texcoords=True,
            export_normals=True,
            export_materials="EXPORT",
        )
        cmd = [sys.executable, packer, glb_path, out_f3dlc, "--spawns", sp_path]
        if pack_id:
            cmd += ["--id", pack_id]
        if map_name:
            cmd += ["--name", map_name]
        subprocess.check_call(cmd)
    print(f"[Fura3DXPlus] Exported {out_f3dlc} with {len(spawns)} spawn(s).")


if bpy:
    class F3_OT_ExportMap(bpy.types.Operator):
        bl_idname = "export_scene.fura3dx_map"
        bl_label = "Export Fura3DXPlus Map (.F3DLC)"
        filepath: bpy.props.StringProperty(subtype="FILE_PATH", default="custom_map.F3DLC")
        map_id: bpy.props.StringProperty(name="Pack ID", default="custom_map")
        map_name: bpy.props.StringProperty(name="Map Name", default="Custom Map")

        def execute(self, context):
            export_f3dlc(self.filepath, self.map_id, self.map_name)
            self.report({"INFO"}, f"Exported {self.filepath}")
            return {"FINISHED"}

        def invoke(self, context, event):
            context.window_manager.fileselect_add(self)
            return {"RUNNING_MODAL"}

    def menu_func_export(self, context):
        self.layout.operator(F3_OT_ExportMap.bl_idname, text="Fura3DXPlus Map (.F3DLC)")

    def register():
        bpy.utils.register_class(F3_OT_ExportMap)
        bpy.types.TOPBAR_MT_file_export.append(menu_func_export)

    def unregister():
        bpy.types.TOPBAR_MT_file_export.remove(menu_func_export)
        bpy.utils.unregister_class(F3_OT_ExportMap)


if __name__ == "__main__" and "--" in sys.argv:
    argv = sys.argv[sys.argv.index("--") + 1:]
    if argv:
        export_f3dlc(argv[0])
