//! `.glb` / `.obj` to `map.wpk`, `map.wcl` and `minimap.png`: a port of `tools/pack_custom_map.py`.
//! `.wpk` and `.wcl` come out byte for byte as Python's (tests/python_parity.rs), so the arithmetic is in
//! the same precision and order as there: keep the two in step.

use crate::DU_PER_M;
use image::{Rgba, RgbaImage};
use serde_json::Value;
use std::collections::{BTreeMap, HashMap};
use std::fs;
use std::path::Path;

pub struct Mesh {
    name: String,
    tex: String,
    pos: Vec<[f32; 3]>, // metres
    uv: Vec<[f32; 2]>,
    rgba: Vec<[u8; 4]>,
    idx: Vec<[usize; 3]>,
}

pub struct Scene {
    meshes: Vec<Mesh>,
    textures: BTreeMap<String, RgbaImage>,
}

type Res<T> = Result<T, String>;

pub fn load(path: &Path) -> Res<Scene> {
    let ext = path.extension().and_then(|e| e.to_str()).unwrap_or("").to_ascii_lowercase();
    let scene = match ext.as_str() {
        "obj" => load_obj(path)?,
        "glb" => load_glb(&fs::read(path).map_err(|e| e.to_string())?)?,
        _ => return Err("only .glb and .obj meshes".into()),
    };
    for m in &scene.meshes {
        if m.idx.iter().flatten().any(|&i| i >= m.pos.len() || i >= m.uv.len()) {
            return Err(format!("mesh {}: a face uses a vertex that is not there", m.name));
        }
    }
    Ok(scene)
}

fn default_textures() -> BTreeMap<String, RgbaImage> {
    BTreeMap::from([("default".to_string(), RgbaImage::from_pixel(64, 64, Rgba([185, 190, 196, 255])))])
}

fn image_from(bytes: &[u8]) -> Res<RgbaImage> {
    image::load_from_memory(bytes).map(|i| i.to_rgba8()).map_err(|e| format!("texture: {e}"))
}

// ---------- small vector maths, in f32 as numpy does it ----------

fn sub(a: [f32; 3], b: [f32; 3]) -> [f32; 3] {
    [a[0] - b[0], a[1] - b[1], a[2] - b[2]]
}
fn cross(a: [f32; 3], b: [f32; 3]) -> [f32; 3] {
    [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
}
fn dot(a: [f32; 3], b: [f32; 3]) -> f32 {
    a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
}
fn unit(v: [f32; 3], len: f32) -> [f32; 3] {
    [v[0] / len, v[1] / len, v[2] / len]
}

/// Sun and sky light baked into the vertex colour (.obj only).
fn shade(n: [f32; 3]) -> [u8; 4] {
    let sun = [0.45f32, 0.82, 0.35];
    let sun = unit(sun, dot(sun, sun).sqrt());
    let lit = (0.56 + 0.44 * f64::from(dot(n, sun)).max(0.0)).clamp(0.38, 1.0);
    let c = (255.0 * lit) as u8;
    [c, c, c, 255]
}

// ---------- .obj ----------

/// An .obj index: from 1, or negative from the end. `None` when absent.
fn obj_index(tok: Option<&str>, len: usize) -> Res<Option<usize>> {
    let Some(t) = tok.filter(|t| !t.is_empty()) else { return Ok(None) };
    let i: i64 = t.parse().map_err(|_| format!("bad face index \"{t}\""))?;
    let i = if i > 0 { i - 1 } else { len as i64 + i };
    usize::try_from(i).map(Some).map_err(|_| format!("bad face index \"{t}\""))
}

fn floats<const N: usize>(parts: &[&str]) -> Res<[f64; N]> {
    let mut out = [0.0; N];
    for (o, p) in out.iter_mut().zip(parts) {
        *o = p.parse().map_err(|_| format!("bad number \"{p}\""))?;
    }
    Ok(out)
}

fn load_obj(path: &Path) -> Res<Scene> {
    let base = path.parent().unwrap_or(Path::new("."));
    let text = String::from_utf8_lossy(&fs::read(path).map_err(|e| e.to_string())?).into_owned();
    let mut verts: Vec<[f32; 3]> = Vec::new();
    let mut uvs: Vec<[f32; 2]> = Vec::new();
    let mut mtl_tex: HashMap<String, String> = HashMap::new();
    let (mut object, mut material) = ("default".to_string(), "default".to_string());
    // (object, material) in the order first used
    let mut order: HashMap<(String, String), usize> = HashMap::new();
    let mut groups: Vec<((String, String), Vec<[(usize, Option<usize>); 3]>)> = Vec::new();
    for line in text.lines() {
        let line = line.trim();
        let parts: Vec<&str> = line.split_whitespace().collect();
        match parts.as_slice() {
            ["mtllib", rest @ ..] if !rest.is_empty() => {
                if let Ok(mtl) = fs::read(base.join(rest.join(" "))) {
                    let mut name = None;
                    for l in String::from_utf8_lossy(&mtl).lines().map(str::trim) {
                        if let Some(n) = l.strip_prefix("newmtl ") {
                            name = Some(n.trim().to_string());
                        } else if let (Some(t), Some(n)) = (l.strip_prefix("map_Kd "), &name) {
                            mtl_tex.insert(n.clone(), t.trim().to_string());
                        }
                    }
                }
            }
            ["o" | "g", n, ..] => object = n.to_string(),
            ["usemtl", n, ..] => material = n.to_string(),
            ["v", rest @ ..] if rest.len() >= 3 => {
                let v: [f64; 3] = floats(rest)?;
                verts.push([v[0] as f32, v[1] as f32, v[2] as f32]);
            }
            ["vt", rest @ ..] if rest.len() >= 2 => {
                let v: [f64; 2] = floats(rest)?;
                uvs.push([v[0] as f32, (1.0 - v[1]) as f32]);
            }
            ["f", rest @ ..] if rest.len() >= 3 => {
                let mut poly = Vec::new();
                for tok in rest {
                    let mut s = tok.split('/');
                    let v = obj_index(s.next(), verts.len())?.filter(|&i| i < verts.len()).ok_or("face without a vertex")?;
                    poly.push((v, obj_index(s.next(), uvs.len())?));
                }
                let key = (object.clone(), material.clone());
                let at = *order.entry(key.clone()).or_insert_with(|| {
                    groups.push((key, Vec::new()));
                    groups.len() - 1
                });
                groups[at].1.extend((1..poly.len() - 1).map(|k| [poly[0], poly[k], poly[k + 1]]));
            }
            _ => {}
        }
    }

    let mut textures = default_textures();
    let mut meshes = Vec::new();
    for ((object, material), tris) in groups {
        let mut tex = "default".to_string();
        if let Some(bytes) = mtl_tex.get(&material).and_then(|f| fs::read(base.join(f)).ok()) {
            tex = material.clone();
            if !textures.contains_key(&tex) {
                textures.insert(tex.clone(), image_from(&bytes)?);
            }
        }
        let mut m = Mesh { name: format!("{object}_{material}"), tex, pos: vec![], uv: vec![], rgba: vec![], idx: vec![] };
        for tri in tris {
            let p: [[f32; 3]; 3] = std::array::from_fn(|i| verts[tri[i].0]);
            let n = cross(sub(p[1], p[0]), sub(p[2], p[0]));
            let len = dot(n, n).sqrt();
            let n = if len > 1e-6 { unit(n, len) } else { [0.0, 1.0, 0.0] };
            let first = m.pos.len();
            for (_, t) in tri {
                m.uv.push(t.and_then(|t| uvs.get(t).copied()).unwrap_or([0.0, 0.0]));
                m.rgba.push(shade(n));
            }
            m.pos.extend(p);
            m.idx.push([first, first + 1, first + 2]);
        }
        meshes.push(m);
    }
    Ok(Scene { meshes, textures })
}

// ---------- .glb ----------

type Mat = [[f64; 4]; 4];
const IDENTITY: Mat = [[1., 0., 0., 0.], [0., 1., 0., 0.], [0., 0., 1., 0.], [0., 0., 0., 1.]];

fn mul(a: &Mat, b: &Mat) -> Mat {
    std::array::from_fn(|r| std::array::from_fn(|c| (0..4).map(|k| a[r][k] * b[k][c]).sum()))
}

fn list(v: &Value) -> &[Value] {
    v.as_array().map(Vec::as_slice).unwrap_or_default()
}

fn nums<const N: usize>(v: &Value, default: [f64; N]) -> [f64; N] {
    std::array::from_fn(|i| v[i].as_f64().unwrap_or(default[i]))
}

fn local_matrix(n: &Value) -> Mat {
    if n["matrix"].is_array() {
        return std::array::from_fn(|r| std::array::from_fn(|c| n["matrix"][c * 4 + r].as_f64().unwrap_or(0.0))); // column-major
    }
    let [x, y, z, w] = nums(&n["rotation"], [0., 0., 0., 1.]);
    let s = nums(&n["scale"], [1., 1., 1.]);
    let t = nums(&n["translation"], [0., 0., 0.]);
    let rot = [
        [1.0 - 2.0 * (y * y + z * z), 2.0 * (x * y - z * w), 2.0 * (x * z + y * w)],
        [2.0 * (x * y + z * w), 1.0 - 2.0 * (x * x + z * z), 2.0 * (y * z - x * w)],
        [2.0 * (x * z - y * w), 2.0 * (y * z + x * w), 1.0 - 2.0 * (x * x + y * y)],
    ];
    let mut m = IDENTITY;
    for r in 0..3 {
        for c in 0..3 {
            m[r][c] = rot[r][c] * s[c];
        }
        m[r][3] = t[r];
    }
    m
}

/// (mesh index, world matrix) for every node with a mesh.
fn placements(gltf: &Value) -> Vec<(usize, Mat)> {
    let nodes = list(&gltf["nodes"]);
    let mut placed = Vec::new();
    let children: Vec<u64> = nodes.iter().flat_map(|n| list(&n["children"])).filter_map(Value::as_u64).collect();
    // a stack, children pushed backwards: the same order as Python's recursion
    let mut stack: Vec<(usize, Mat, u32)> = (0..nodes.len()).rev().filter(|&i| !children.contains(&(i as u64))).map(|i| (i, IDENTITY, 0)).collect();
    while let Some((i, parent, depth)) = stack.pop() {
        let Some(n) = nodes.get(i) else { continue };
        let world = mul(&parent, &local_matrix(n));
        if let Some(m) = n["mesh"].as_u64() {
            placed.push((m as usize, world));
        }
        if depth < 64 {
            stack.extend(list(&n["children"]).iter().rev().filter_map(Value::as_u64).map(|c| (c as usize, world, depth + 1)));
        }
    }
    if placed.is_empty() {
        placed = (0..list(&gltf["meshes"]).len()).map(|i| (i, IDENTITY)).collect();
    }
    placed
}

fn view_bytes<'a>(gltf: &Value, bin: &'a [u8], view: &Value) -> Res<&'a [u8]> {
    let v = &gltf["bufferViews"][view.as_u64().ok_or("accessor without data")? as usize];
    let off = v["byteOffset"].as_u64().unwrap_or(0) as usize;
    let len = v["byteLength"].as_u64().ok_or("bad bufferView")? as usize;
    bin.get(off..off.saturating_add(len)).ok_or_else(|| "bufferView outside the file".into())
}

/// An accessor as rows of numbers.
fn accessor(gltf: &Value, bin: &[u8], index: &Value) -> Res<(usize, Vec<f64>)> {
    let a = &gltf["accessors"][index.as_u64().ok_or("missing accessor")? as usize];
    let data = view_bytes(gltf, bin, &a["bufferView"])?;
    let kind = a["componentType"].as_u64().unwrap_or(0);
    let size = match kind {
        5120 | 5121 => 1,
        5122 | 5123 => 2,
        5125 | 5126 => 4,
        _ => return Err(format!("unknown component type {kind}")),
    };
    let comps = match a["type"].as_str() {
        Some("SCALAR") => 1,
        Some("VEC2") => 2,
        Some("VEC3") => 3,
        Some("VEC4") => 4,
        _ => return Err("unsupported accessor type".into()),
    };
    let stride = gltf["bufferViews"][a["bufferView"].as_u64().unwrap_or(0) as usize]["byteStride"].as_u64().map_or(size * comps, |s| s as usize);
    let start = a["byteOffset"].as_u64().unwrap_or(0) as usize;
    let count = a["count"].as_u64().unwrap_or(0) as usize;
    let mut out = Vec::new();
    for i in 0..count {
        for c in 0..comps {
            let at = start + i * stride + c * size;
            let b = data.get(at..at + size).ok_or("accessor outside its bufferView")?;
            let mut w = [0u8; 4];
            w[..size].copy_from_slice(b);
            out.push(match kind {
                5120 => f64::from(w[0] as i8),
                5121 => f64::from(w[0]),
                5122 => f64::from(i16::from_le_bytes([w[0], w[1]])),
                5123 => f64::from(u16::from_le_bytes([w[0], w[1]])),
                5125 => f64::from(u32::from_le_bytes(w)),
                _ => f64::from(f32::from_le_bytes(w)),
            });
        }
    }
    Ok((comps, out))
}

fn load_glb(data: &[u8]) -> Res<Scene> {
    if data.get(..4) != Some(b"glTF") {
        return Err("not a .glb file".into());
    }
    let word = |o: usize| data.get(o..o + 4).map(|b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]));
    let (mut json, mut bin): (Value, &[u8]) = (Value::Null, &[]);
    let mut off = 12;
    while let (Some(len), Some(kind)) = (word(off), word(off + 4)) {
        let chunk = data.get(off + 8..off + 8 + len as usize).ok_or("truncated .glb")?;
        off += 8 + len as usize;
        match kind {
            0x4E4F534A => json = serde_json::from_slice(chunk).map_err(|e| e.to_string())?,
            0x004E4942 => bin = chunk,
            _ => {}
        }
    }

    let mut textures = default_textures();
    let mut material_tex: HashMap<usize, String> = HashMap::new();
    for (i, mat) in list(&json["materials"]).iter().enumerate() {
        let Some(t) = mat["pbrMetallicRoughness"]["baseColorTexture"]["index"].as_u64() else { continue };
        let source = json["textures"][t as usize]["source"].as_u64().ok_or("texture without an image")?;
        let view = &json["images"][source as usize]["bufferView"];
        if view.is_u64() {
            let name = format!("mat_{i}");
            textures.insert(name.clone(), image_from(view_bytes(&json, bin, view)?)?);
            material_tex.insert(i, name);
        }
    }

    let mut meshes = Vec::new();
    for (mesh_index, w) in placements(&json) {
        let mesh = &json["meshes"][mesh_index];
        let name = mesh["name"].as_str().unwrap_or("mesh");
        for (pi, prim) in list(&mesh["primitives"]).iter().enumerate() {
            let attrs = &prim["attributes"];
            let (n, flat) = accessor(&json, bin, &attrs["POSITION"])?;
            if n != 3 {
                return Err("POSITION must be VEC3".into());
            }
            let pos: Vec<[f32; 3]> = flat
                .chunks_exact(3)
                .map(|p| {
                    let p = [f64::from(p[0] as f32), f64::from(p[1] as f32), f64::from(p[2] as f32)];
                    std::array::from_fn(|r| (p[0] * w[r][0] + p[1] * w[r][1] + p[2] * w[r][2] + w[r][3]) as f32)
                })
                .collect();
            let uv = if attrs["TEXCOORD_0"].is_u64() {
                let (n, flat) = accessor(&json, bin, &attrs["TEXCOORD_0"])?;
                flat.chunks_exact(n.max(2)).map(|u| [u[0] as f32, u[1] as f32]).collect()
            } else {
                vec![[0.0, 0.0]; pos.len()]
            };
            let flat: Vec<usize> = if prim["indices"].is_u64() {
                accessor(&json, bin, &prim["indices"])?.1.iter().map(|&i| i as usize).collect()
            } else {
                (0..pos.len()).collect()
            };
            if flat.len() % 3 != 0 {
                return Err(format!("mesh {name}: not triangles"));
            }
            let det = w[0][0] * (w[1][1] * w[2][2] - w[1][2] * w[2][1]) - w[0][1] * (w[1][0] * w[2][2] - w[1][2] * w[2][0])
                + w[0][2] * (w[1][0] * w[2][1] - w[1][1] * w[2][0]);
            // a mirrored object: keep the faces' front outwards
            let idx = flat.chunks_exact(3).map(|t| if det < 0.0 { [t[2], t[1], t[0]] } else { [t[0], t[1], t[2]] }).collect();
            let tex = prim["material"].as_u64().and_then(|m| material_tex.get(&(m as usize))).map_or("default", String::as_str);
            let rgba = vec![[230, 230, 230, 255]; pos.len()];
            meshes.push(Mesh { name: format!("{name}_{pi}"), tex: tex.into(), pos, uv, rgba, idx });
        }
    }
    Ok(Scene { meshes, textures })
}

// ---------- textures: Pillow's LANCZOS resize, bit for bit ----------

/// For each output pixel: the first input pixel and the 22-bit fixed-point weights.
fn coefficients(input: u32, output: u32) -> Vec<(usize, Vec<i64>)> {
    let sinc = |x: f64| {
        if x == 0.0 {
            1.0
        } else {
            let x = x * std::f64::consts::PI;
            x.sin() / x
        }
    };
    let lanczos = |x: f64| if (-3.0..3.0).contains(&x) { sinc(x) * sinc(x / 3.0) } else { 0.0 };
    let scale = f64::from(input) / f64::from(output);
    let filter_scale = scale.max(1.0);
    let support = 3.0 * filter_scale;
    (0..output)
        .map(|x| {
            let centre = (f64::from(x) + 0.5) * scale;
            let first = ((centre - support + 0.5) as i64).max(0);
            let end = ((centre + support + 0.5) as i64).min(i64::from(input));
            let mut k: Vec<f64> = (0..end - first).map(|i| lanczos(((i + first) as f64 - centre + 0.5) * (1.0 / filter_scale))).collect();
            let sum: f64 = k.iter().sum();
            if sum != 0.0 {
                k.iter_mut().for_each(|w| *w /= sum);
            }
            let fixed = k.iter().map(|&w| ((if w < 0.0 { -0.5 } else { 0.5 }) + w * f64::from(1u32 << 22)) as i64).collect();
            (first as usize, fixed)
        })
        .collect()
}

fn resample(src: &RgbaImage, w: u32, h: u32, horizontal: bool) -> RgbaImage {
    let c = if horizontal { coefficients(src.width(), w) } else { coefficients(src.height(), h) };
    RgbaImage::from_fn(w, h, |x, y| {
        let (first, k) = &c[if horizontal { x } else { y } as usize];
        let mut sum = [1i64 << 21; 4];
        for (i, &weight) in k.iter().enumerate() {
            let at = (first + i) as u32;
            let p = src.get_pixel(if horizontal { at } else { x }, if horizontal { y } else { at });
            for b in 0..4 {
                sum[b] += i64::from(p[b]) * weight;
            }
        }
        Rgba(sum.map(|s| (s >> 22).clamp(0, 255) as u8))
    })
}

fn resize(src: &RgbaImage, w: u32, h: u32) -> RgbaImage {
    // Pillow filters with the colour multiplied by alpha
    let mut im = src.clone();
    for p in im.pixels_mut() {
        for b in 0..3 {
            let t = u32::from(p[b]) * u32::from(p[3]) + 128;
            p[b] = (((t >> 8) + t) >> 8) as u8;
        }
    }
    if w != im.width() {
        im = resample(&im, w, im.height(), true);
    }
    if h != im.height() {
        im = resample(&im, w, h, false);
    }
    for p in im.pixels_mut() {
        let a = u32::from(p[3]);
        if a != 0 && a != 255 {
            for b in 0..3 {
                p[b] = (255 * u32::from(p[b]) / a).min(255) as u8;
            }
        }
    }
    im
}

/// The nearest power of two, 4..512.
fn power_of_two(n: u32) -> u32 {
    (1u32 << (f64::from(n.max(4)).log2().round() as u32).max(2)).min(512)
}

// ---------- writers ----------

fn put(out: &mut Vec<u8>, words: &[u32]) {
    words.iter().for_each(|w| out.extend(w.to_le_bytes()));
}
fn put_floats(out: &mut Vec<u8>, v: &[f32]) {
    v.iter().for_each(|f| out.extend(f.to_le_bytes()));
}

fn blob(data: &mut Vec<u8>, bytes: &[u8]) -> u32 {
    data.resize(data.len().next_multiple_of(4), 0);
    let off = data.len() as u32;
    data.extend_from_slice(bytes);
    off
}

type Vertex = ([f32; 3], [f32; 2], [u8; 4]);

pub fn wpk2(scene: &Scene, chunk_m: f32) -> Vec<u8> {
    let chunk_du = chunk_m * DU_PER_M;
    // chunk (x, z) -> texture -> triangles
    let mut chunks: BTreeMap<(i64, i64), BTreeMap<u16, Vec<[Vertex; 3]>>> = BTreeMap::new();
    let tex_id: HashMap<&str, u16> = scene.textures.keys().enumerate().map(|(i, n)| (n.as_str(), i as u16)).collect();
    for m in &scene.meshes {
        let tex = tex_id.get(m.tex.as_str()).copied().unwrap_or(u16::MAX);
        for t in &m.idx {
            let v: [Vertex; 3] = std::array::from_fn(|i| {
                let p = m.pos[t[i]];
                ([p[0] * DU_PER_M, p[1] * DU_PER_M, p[2] * DU_PER_M], m.uv[t[i]], m.rgba[t[i]])
            });
            let cell = |axis: usize| (((v[0].0[axis] + v[1].0[axis] + v[2].0[axis]) / 3.0) / chunk_du).floor() as i64;
            chunks.entry((cell(0), cell(2))).or_default().entry(tex).or_default().push(v);
        }
    }

    let mut data = Vec::new();
    let mut textures = Vec::new(); // (name, w, h, offset, size)
    for (name, im) in &scene.textures {
        let (w, h) = (power_of_two(im.width()), power_of_two(im.height()));
        let resized;
        let im = if (w, h) == im.dimensions() {
            im
        } else {
            resized = resize(im, w, h);
            &resized
        };
        textures.push((name, w, h, blob(&mut data, im.as_raw()), im.as_raw().len() as u32));
    }

    let mut chunk_recs = Vec::new(); // (lo, hi, first batch, batches)
    let mut batches = Vec::new(); // (texture, vertex offset, count, index offset)
    for by_tex in chunks.values() {
        let first = batches.len() as u32;
        let (mut lo, mut hi) = ([1e30f32; 3], [-1e30f32; 3]);
        for (&tex, tris) in by_tex {
            for part in tris.chunks(18000) {
                let (mut vtx, mut idx) = (Vec::new(), Vec::new());
                for (i, (p, uv, c)) in part.iter().flatten().enumerate() {
                    for k in 0..3 {
                        lo[k] = lo[k].min(p[k]);
                        hi[k] = hi[k].max(p[k]);
                    }
                    put_floats(&mut vtx, p);
                    put_floats(&mut vtx, uv);
                    vtx.extend_from_slice(c);
                    idx.extend((i as u16).to_le_bytes());
                }
                let count = (part.len() * 3) as u32;
                let voff = blob(&mut data, &vtx);
                batches.push((tex, voff, count, blob(&mut data, &idx)));
            }
        }
        chunk_recs.push((lo, hi, first, batches.len() as u32 - first));
    }

    let tex_off = 32u32;
    let chunk_off = tex_off + textures.len() as u32 * 64;
    let batch_off = chunk_off + chunk_recs.len() as u32 * 36;
    let base = (batch_off + batches.len() as u32 * 20).next_multiple_of(4);
    let mut out = b"WPK2".to_vec();
    put(&mut out, &[textures.len() as u32, chunk_recs.len() as u32, batches.len() as u32]);
    put_floats(&mut out, &[chunk_du]);
    put(&mut out, &[tex_off, chunk_off, batch_off]);
    for (name, w, h, off, size) in textures {
        // latin-1, 47 characters at most, NUL padded
        let mut field: Vec<u8> = name.chars().take(47).map(|c| u8::try_from(u32::from(c)).unwrap_or(b'?')).collect();
        field.resize(48, 0);
        out.extend(field);
        out.extend((w as u16).to_le_bytes());
        out.extend((h as u16).to_le_bytes());
        put(&mut out, &[16, base + off, size]); // 16: RGBA8
    }
    for (lo, hi, first, n) in chunk_recs {
        put_floats(&mut out, &lo);
        put_floats(&mut out, &hi);
        put(&mut out, &[first, n, 0]); // group 0: ground
    }
    for (tex, voff, count, ioff) in batches {
        out.extend(tex.to_le_bytes());
        out.extend(0u16.to_le_bytes()); // flags
        put(&mut out, &[base + voff, count, base + ioff, count]);
    }
    out.resize(base as usize, 0);
    out.extend(data);
    out
}

fn surface(name: &str) -> u32 {
    let has = |keys: &[&str]| keys.iter().any(|k| name.contains(k));
    if has(&["water", "ocean", "sea", "river", "lake"]) {
        4
    } else if has(&["dirt", "sand", "gravel", "mud", "trail", "offroad"]) {
        1
    } else if has(&["grass", "lawn", "park", "meadow"]) {
        2
    } else if has(&["curb", "kerb", "sidewalk", "pavement"]) {
        3
    } else {
        0
    }
}

const NO_COLLISION: [&str; 14] =
    ["nocol", "leaf", "leaves", "foliage", "bush", "shrub", "grass_card", "wire", "cable", "lamp_glow", "halo", "flare", "sky", "cloud"];

pub struct Collision {
    pub wcl: Vec<u8>,
    /// min x, min z, max x, max z in metres
    pub bounds: [f64; 4],
    pub ground_tris: usize,
    pub wall_tris: usize,
    ground: Vec<([[f32; 3]; 3], u32)>,
}

/// Ground where a face looks up, walls where it is steep; names set the surface and what is left out.
pub fn wcl2(scene: &Scene, cell_m: f64) -> Res<Collision> {
    let mut tris: Vec<([f32; 9], u32)> = Vec::new();
    let mut ground = Vec::new();
    let mut bounds = [1e30f64, 1e30, -1e30, -1e30];
    let mut walls = 0;
    for m in &scene.meshes {
        let name = m.name.to_lowercase();
        if name.contains("decal") || NO_COLLISION.iter().any(|t| name.contains(t)) {
            continue;
        }
        let surf = surface(&name);
        let force_wall = name.starts_with("wall_") || name.contains("barrier") || name.contains("guardrail");
        for t in &m.idx {
            let p: [[f32; 3]; 3] = std::array::from_fn(|i| m.pos[t[i]]);
            let n = cross(sub(p[1], p[0]), sub(p[2], p[0]));
            let area2 = dot(n, n).sqrt();
            if f64::from(area2) < 0.10 {
                continue; // decorative micro-triangle
            }
            let ny = f64::from(n[1] / area2);
            let kind = if force_wall {
                1
            } else if ny >= 0.65 {
                ground.push((p, surf));
                surf << 8
            } else if ny <= -0.65 {
                continue; // a ceiling: overpasses and tunnels stay clear
            } else {
                1 | surf << 8
            };
            walls += usize::from(kind & 0xFF == 1);
            tris.push((std::array::from_fn(|i| p[i / 3][i % 3] * DU_PER_M), kind));
            for q in p {
                let (x, z) = (f64::from(q[0]), f64::from(q[2]));
                bounds = [bounds[0].min(x), bounds[1].min(z), bounds[2].max(x), bounds[3].max(z)];
            }
        }
    }
    if tris.is_empty() {
        return Err("no triangles to collide with".into());
    }

    let du = f64::from(DU_PER_M);
    let cell_du = cell_m * du;
    let (x0, z0) = ((bounds[0] - cell_m) * du, (bounds[1] - cell_m) * du);
    let cells = |lo: f64, hi: f64| (((hi - lo) + 2.0 * cell_m) / cell_m).ceil().max(1.0);
    let (gw, gh) = (cells(bounds[0], bounds[2]), cells(bounds[1], bounds[3]));
    if gw * gh > 4e6 {
        return Err("the map is too wide for this collision cell size".into());
    }
    let (gw, gh) = (gw as usize, gh as usize);
    let mut grid = vec![Vec::new(); gw * gh];
    for (ti, (v, _)) in tris.iter().enumerate() {
        let span = |a: usize, origin: f64, n: usize| {
            let at = |x: f32| (((x - origin as f32) / cell_du as f32).floor() as i64).clamp(0, n as i64 - 1) as usize;
            at(v[a].min(v[a + 3]).min(v[a + 6]))..=at(v[a].max(v[a + 3]).max(v[a + 6]))
        };
        for cz in span(2, z0, gh) {
            for cx in span(0, x0, gw) {
                grid[cz * gw + cx].push(ti as u32);
            }
        }
    }

    let tri_off = 40 + (gw * gh * 8) as u32;
    let mut out = b"WCL2".to_vec();
    put(&mut out, &[tris.len() as u32]);
    put_floats(&mut out, &[cell_du as f32, x0 as f32, z0 as f32]);
    put(&mut out, &[gw as u32, gh as u32, 40, tri_off, tri_off + tris.len() as u32 * 40]);
    let mut cursor = 0u32;
    for bucket in &grid {
        put(&mut out, &[cursor, bucket.len() as u32]);
        cursor += bucket.len() as u32;
    }
    for (v, kind) in &tris {
        put_floats(&mut out, v);
        put(&mut out, &[*kind]);
    }
    grid.iter().for_each(|bucket| put(&mut out, bucket));
    Ok(Collision { wcl: out, bounds, ground_tris: ground.len(), wall_tris: walls, ground })
}

/// The top-down picture of the drivable ground: +x right, row 0 = min z. (Not the same pixels as Pillow's at the edges.)
pub fn minimap(c: &Collision) -> RgbaImage {
    const SIZE: u32 = 512;
    let b = c.bounds;
    let span = (b[2] - b[0]).max(b[3] - b[1]).max(10.0);
    let (cx, cz) = (0.5 * (b[0] + b[2]), 0.5 * (b[1] + b[3]));
    let scale = 0.90 * f64::from(SIZE) / span;
    let half = f64::from(SIZE) * 0.5;
    let mut img = RgbaImage::from_pixel(SIZE, SIZE, Rgba([14, 18, 26, 210]));
    for (tri, surf) in &c.ground {
        let color = Rgba(match surf {
            1 => [178, 138, 92, 255],
            2 => [88, 148, 86, 255],
            3 => [235, 110, 90, 255],
            4 => [55, 118, 185, 255],
            _ => [195, 202, 214, 255],
        });
        let p: [(f64, f64); 3] = tri.map(|q| ((half + (f64::from(q[0]) - cx) * scale).floor(), (half + (f64::from(q[2]) - cz) * scale).floor()));
        let edge = |a: (f64, f64), b: (f64, f64), x: f64, y: f64| (b.0 - a.0) * (y - a.1) - (b.1 - a.1) * (x - a.0);
        let area = edge(p[0], p[1], p[2].0, p[2].1);
        let clip = |v: f64| v.clamp(0.0, f64::from(SIZE - 1)) as u32;
        for y in clip(p[0].1.min(p[1].1).min(p[2].1))..=clip(p[0].1.max(p[1].1).max(p[2].1)) {
            for x in clip(p[0].0.min(p[1].0).min(p[2].0))..=clip(p[0].0.max(p[1].0).max(p[2].0)) {
                let inside = (0..3).all(|i| edge(p[i], p[(i + 1) % 3], f64::from(x), f64::from(y)) * area >= 0.0);
                if inside && area != 0.0 {
                    img.put_pixel(x, y, color);
                }
            }
        }
        // the edges too, so a sliver of road still shows
        for i in 0..3 {
            let (a, b) = (p[i], p[(i + 1) % 3]);
            let steps = (b.0 - a.0).abs().max((b.1 - a.1).abs()).max(1.0);
            for s in 0..=steps as u32 {
                let t = f64::from(s) / steps;
                img.put_pixel(clip((a.0 + (b.0 - a.0) * t).round()), clip((a.1 + (b.1 - a.1) * t).round()), color);
            }
        }
    }
    img
}

/// Builds `map.wpk`, `map.wcl` and `minimap.png` in a pack folder and points the manifest at them.
pub fn import(dir: &Path, input: &Path, m: &mut Value, chunk_m: f32, cell_m: f64) -> Res<String> {
    if !(chunk_m >= 10.0 && cell_m >= 5.0) {
        return Err("chunk must be at least 10 m and cell at least 5 m".into());
    }
    let scene = load(input)?;
    let col = wcl2(&scene, cell_m)?;
    let save = |name: &str, bytes: &[u8]| fs::write(dir.join(name), bytes).map_err(|e| format!("{name}: {e}"));
    save("map.wpk", &wpk2(&scene, chunk_m))?;
    save("map.wcl", &col.wcl)?;
    minimap(&col).save(dir.join("minimap.png")).map_err(|e| format!("minimap.png: {e}"))?;
    let o = m.as_object_mut().ok_or("manifest is not an object")?;
    let bounds: Vec<f64> = col.bounds.iter().map(|v| (v * 100.0).round() / 100.0).collect();
    for (k, v) in [("wpk_day", "map.wpk"), ("wcl", "map.wcl"), ("minimap", "minimap.png")] {
        o.insert(k.into(), v.into());
    }
    o.insert("minimap_bounds".into(), bounds.into());
    Ok(format!("imported: {} ground and {} wall triangles, {} textures", col.ground_tris, col.wall_tris, scene.textures.len()))
}
