//! The Rust mesh builders against `tools/pack_custom_map.py`: `.wpk` and `.wcl` byte for byte.
//! Skipped when Python with numpy and Pillow is not there.

use dlc_kit::mesh;
use std::path::{Path, PathBuf};
use std::process::Command;

/// Writes a textured .obj and a .glb (moved, turned, mirrored nodes), then Python's output for both.
const PY: &str = r#"
import json, math, struct, sys, io
sys.path.insert(0, sys.argv[1])
import numpy as np
from PIL import Image
import pack_custom_map as pcm
out = sys.argv[2]
rng = np.random.default_rng(7)
# textures that need the resize: odd sizes, with alpha
def tex(w, h): return Image.fromarray(rng.integers(0, 256, (h, w, 4), dtype=np.uint8), "RGBA")
tex(300, 77).save(out + "/a.png"); tex(5, 900).save(out + "/b.png")
meshes, textures, _ = pcm.generate_sample_sandbox()
with open(out + "/s.mtl", "w") as f:
    f.write("newmtl ta\nmap_Kd a.png\nnewmtl tb\nmap_Kd b.png\n")
with open(out + "/s.obj", "w") as f:
    f.write("mtllib s.mtl\n")
    base = 1
    for k, m in enumerate(meshes):
        f.write("o %s\nusemtl %s\n" % (m["name"], ("ta", "tb", "none")[k % 3]))
        for p in m["pos"]:
            p = np.asarray(p, dtype=float) + rng.normal(0, 0.01, 3)
            f.write("v %.6f %.6f %.6f\n" % tuple(p))
        for u in m["uv"]:
            f.write("vt %.5f %.5f\n" % (u[0], u[1]))
        for t in m["idx"]:
            f.write("f " + " ".join("%d/%d" % (base + i, base + i) for i in t) + "\n")
        base += len(m["pos"])
# glb: one noisy grid, placed four times
n = 24
pos = np.array([[x * 7.3, math.sin(x * 0.7) * math.cos(z * 0.4) * 6.0, z * 6.1] for z in range(n) for x in range(n)], dtype=np.float32)
uv = (pos[:, [0, 2]] / 31.0).astype(np.float32)
idx = []
for z in range(n - 1):
    for x in range(n - 1):
        a = z * n + x
        idx += [a, a + n, a + 1, a + 1, a + n, a + n + 1]
idx = np.array(idx, dtype=np.uint16)
png = io.BytesIO(); tex(130, 63).save(png, "PNG")
blobs = [pos.tobytes(), uv.tobytes(), idx.tobytes(), png.getvalue()]
views, binb = [], b""
for b in blobs:
    binb += b"\0" * (-len(binb) % 4)
    views.append({"buffer": 0, "byteOffset": len(binb), "byteLength": len(b)})
    binb += b
q = [0.0, math.sin(0.35), 0.0, math.cos(0.35)]
gltf = {"asset": {"version": "2.0"}, "buffers": [{"byteLength": len(binb)}], "bufferViews": views,
    "accessors": [{"bufferView": 0, "componentType": 5126, "count": len(pos), "type": "VEC3"},
                  {"bufferView": 1, "componentType": 5126, "count": len(uv), "type": "VEC2"},
                  {"bufferView": 2, "componentType": 5123, "count": len(idx), "type": "SCALAR"}],
    "images": [{"bufferView": 3, "mimeType": "image/png"}], "textures": [{"source": 0}],
    "materials": [{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}],
    "meshes": [{"name": "ROAD_grid", "primitives": [{"attributes": {"POSITION": 0, "TEXCOORD_0": 1}, "indices": 2, "material": 0}]},
               {"name": "kerb", "primitives": [{"attributes": {"POSITION": 0}, "indices": 2}]}],
    "nodes": [{"mesh": 0}, {"translation": [400.5, 1.25, -3.0], "rotation": q, "scale": [1.5, 1.0, 0.5], "children": [2]},
              {"mesh": 1, "translation": [0, 0, 250]}, {"mesh": 0, "scale": [-1, 1, 1], "translation": [-50, 0, 0]},
              {"mesh": 1, "matrix": [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 10, 20, -300, 1]}]}
js = json.dumps(gltf).encode(); js += b" " * (-len(js) % 4); binb += b"\0" * (-len(binb) % 4)
with open(out + "/s.glb", "wb") as f:
    f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(js) + len(binb)))
    f.write(struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(binb), 0x004E4942) + binb)
for ext, load in (("obj", pcm.load_obj), ("glb", pcm.load_glb)):
    meshes, textures = load(out + "/s." + ext)
    pcm.write_wpk2(out + "/" + ext + ".wpk", meshes, textures, chunk_m=130.0)
    pcm.build_wcl2(out + "/" + ext + ".wcl", meshes, cell_m=33.0)
"#;

#[test]
fn wpk_and_wcl_match_python() {
    let repo = Path::new(env!("CARGO_MANIFEST_DIR")).join("../..");
    let venv = repo.join(".super3dx/venv/bin/python");
    let python = if venv.is_file() { venv } else { PathBuf::from("python3") };
    let have = Command::new(&python).args(["-c", "import numpy, PIL"]).output().is_ok_and(|o| o.status.success());
    if !have {
        eprintln!("SKIPPED: no Python with numpy and Pillow");
        return;
    }
    let out = std::env::temp_dir().join(format!("dlc_kit-parity-{}", std::process::id()));
    std::fs::create_dir_all(&out).unwrap();
    let run = Command::new(&python).arg("-c").arg(PY).arg(repo.join("tools")).arg(&out).env("PYTHONDONTWRITEBYTECODE", "1").status().unwrap();
    assert!(run.success());
    let mut wrong = Vec::new();
    for ext in ["obj", "glb"] {
        let scene = mesh::load(&out.join(format!("s.{ext}"))).unwrap();
        let ours = [("wpk", mesh::wpk2(&scene, 130.0)), ("wcl", mesh::wcl2(&scene, 33.0).unwrap().wcl)];
        for (kind, bytes) in ours {
            let theirs = std::fs::read(out.join(format!("{ext}.{kind}"))).unwrap();
            if bytes != theirs {
                let at = bytes.iter().zip(&theirs).position(|(a, b)| a != b);
                wrong.push(format!("{ext}.{kind}: {} bytes, Python {}; first difference {at:?}", bytes.len(), theirs.len()));
            }
        }
    }
    assert!(wrong.is_empty(), "{wrong:#?} (files in {})", out.display());
    std::fs::remove_dir_all(&out).unwrap();
}
