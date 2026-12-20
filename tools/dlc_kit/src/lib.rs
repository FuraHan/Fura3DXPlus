//! Fura DLC Kit: reads, checks and packs `.F3DLC` content.
//! The rules here mirror what the game reads (`src/dlc.c`, `src/collide.c`, `src/render.c`).

pub mod mesh;

use serde_json::{json, Value};
use std::fs;
use std::io::{self, Read, Write};
use std::path::{Component, Path, PathBuf};

/// Display units per metre: `.wpk` / `.wcl` store units, `manifest.json` stores metres.
pub const DU_PER_M: f32 = 10.0;

// src/dlc.h limits
const MAX_SPAWNS: usize = 16;
const MAX_GATES: usize = 32;
const MAX_TRACKS: usize = 64;
const MAX_TEX: u32 = 16384; // platform/switch/dkgl.c

#[derive(Debug, Clone, PartialEq)]
pub struct Issue {
    pub error: bool,
    pub key: String,
    pub msg: String,
}

impl std::fmt::Display for Issue {
    fn fmt(&self, f: &mut std::fmt::Formatter) -> std::fmt::Result {
        let level = if self.error { "error" } else { "warning" };
        write!(f, "{level}: {}: {}", self.key, self.msg)
    }
}

#[derive(Default)]
struct Report(Vec<Issue>);

impl Report {
    fn error(&mut self, key: &str, msg: impl Into<String>) {
        self.0.push(Issue { error: true, key: key.into(), msg: msg.into() });
    }
    fn warn(&mut self, key: &str, msg: impl Into<String>) {
        self.0.push(Issue { error: false, key: key.into(), msg: msg.into() });
    }
}

pub fn has_errors(issues: &[Issue]) -> bool {
    issues.iter().any(|i| i.error)
}

// ---------- binary formats ----------

fn u32_at(b: &[u8], o: usize) -> Option<u32> {
    Some(u32::from_le_bytes(b.get(o..o + 4)?.try_into().ok()?))
}
fn f32_at(b: &[u8], o: usize) -> Option<f32> {
    u32_at(b, o).map(f32::from_bits)
}

#[derive(Debug)]
pub struct WpkInfo {
    pub magic: String,
    pub textures: Vec<(String, u16, u16)>,
    pub chunks: u32,
    pub batches: u32,
    pub vertices: u64,
    pub triangles: u64,
    /// min / max in metres
    pub bounds: Option<([f32; 3], [f32; 3])>,
}

pub fn read_wpk(b: &[u8]) -> Result<WpkInfo, String> {
    let magic = match b.get(0..4) {
        Some(m @ (b"WPK1" | b"WPK2" | b"WPK3")) => String::from_utf8_lossy(m).into_owned(),
        _ => return Err("not a WPK1/WPK2/WPK3 file".into()),
    };
    let short = || "truncated file".to_string();
    let head = |o| u32_at(b, o).ok_or_else(short);
    let (n_tex, n_chunk, n_batch) = (head(4)?, head(8)?, head(12)?);
    let (tex_off, chunk_off, batch_off) = (head(20)? as usize, head(24)? as usize, head(28)? as usize);
    let chunk_rec = if magic == "WPK1" { 32 } else { 36 };
    let batch_rec = if magic == "WPK3" { 28 } else { 20 };
    let table = |off: usize, n: u32, rec: usize| -> Result<&[u8], String> {
        off.checked_add(n as usize * rec).and_then(|end| b.get(off..end)).ok_or_else(short)
    };
    let textures = table(tex_off, n_tex, 64)?
        .chunks_exact(64)
        .map(|r| {
            let name = r[..48].split(|&c| c == 0).next().unwrap_or_default();
            let w = u16::from_le_bytes([r[48], r[49]]);
            let h = u16::from_le_bytes([r[50], r[51]]);
            (String::from_utf8_lossy(name).into_owned(), w, h)
        })
        .collect();
    let mut bounds: Option<([f32; 3], [f32; 3])> = None;
    for r in table(chunk_off, n_chunk, chunk_rec)?.chunks_exact(chunk_rec) {
        let v: [f32; 6] = std::array::from_fn(|i| f32_at(r, i * 4).unwrap_or(0.0) / DU_PER_M);
        let (lo, hi) = bounds.get_or_insert(([v[0], v[1], v[2]], [v[3], v[4], v[5]]));
        for i in 0..3 {
            lo[i] = lo[i].min(v[i]);
            hi[i] = hi[i].max(v[i + 3]);
        }
    }
    let (mut vertices, mut triangles) = (0u64, 0u64);
    for r in table(batch_off, n_batch, batch_rec)?.chunks_exact(batch_rec) {
        vertices += u32_at(r, 8).unwrap_or(0) as u64;
        triangles += u32_at(r, 16).unwrap_or(0) as u64 / 3;
    }
    Ok(WpkInfo { magic, textures, chunks: n_chunk, batches: n_batch, vertices, triangles, bounds })
}

/// The ground triangles of a `.wcl`, in metres.
pub struct Wcl {
    ground: Vec<[f32; 9]>,
    /// min x, min z, max x, max z of every triangle
    pub bounds: [f32; 4],
}

impl Wcl {
    pub fn read(b: &[u8]) -> Result<Wcl, String> {
        if !matches!(b.get(0..4), Some(b"WCL1" | b"WCL2")) {
            return Err("not a WCL1/WCL2 file".into());
        }
        let head = |o| u32_at(b, o).ok_or_else(|| "truncated file".to_string());
        let n_tri = head(4)? as usize;
        let cell = f32::from_bits(head(8)?);
        let (gw, gh) = (head(20)?, head(24)?);
        let (cell_off, tri_off, list_off) = (head(28)? as usize, head(32)? as usize, head(36)? as usize);
        if !(cell > 0.0) || gw == 0 || gh == 0 || cell_off >= b.len() || list_off >= b.len() {
            return Err("bad header (cell size, grid or offsets)".into());
        }
        let tris = tri_off
            .checked_add(n_tri * 40)
            .and_then(|end| b.get(tri_off..end))
            .ok_or("triangle table is truncated")?;
        let mut ground = Vec::new();
        let mut bounds = [f32::MAX, f32::MAX, f32::MIN, f32::MIN];
        for r in tris.chunks_exact(40) {
            let v: [f32; 9] = std::array::from_fn(|i| f32_at(r, i * 4).unwrap_or(0.0) / DU_PER_M);
            for p in v.chunks_exact(3) {
                bounds = [bounds[0].min(p[0]), bounds[1].min(p[2]), bounds[2].max(p[0]), bounds[3].max(p[2])];
            }
            if r[36] == 0 {
                ground.push(v);
            }
        }
        if ground.is_empty() {
            return Err("no ground triangles: there is nothing to drive on".into());
        }
        Ok(Wcl { ground, bounds })
    }

    /// Height of the highest ground at (x, z) that is not above `y_top`.
    pub fn ground(&self, x: f32, z: f32, y_top: f32) -> Option<f32> {
        let mut best: Option<f32> = None;
        for t in &self.ground {
            let (a, b, c) = (&t[0..3], &t[3..6], &t[6..9]);
            let d = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
            if d.abs() < 1e-8 {
                continue;
            }
            let l1 = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / d;
            let l2 = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / d;
            let l3 = 1.0 - l1 - l2;
            if l1 < -1e-4 || l2 < -1e-4 || l3 < -1e-4 {
                continue;
            }
            let y = l1 * a[1] + l2 * b[1] + l3 * c[1];
            if y <= y_top && best.map_or(true, |h| y > h) {
                best = Some(y);
            }
        }
        best
    }
}

// ---------- validation ----------

fn str_of<'a>(m: &'a Value, key: &str) -> &'a str {
    m.get(key).and_then(Value::as_str).unwrap_or("")
}

fn vec3(v: Option<&Value>) -> Option<[f32; 3]> {
    let a = v?.as_array()?;
    if a.len() != 3 {
        return None;
    }
    Some([a[0].as_f64()? as f32, a[1].as_f64()? as f32, a[2].as_f64()? as f32])
}

fn safe_rel(p: &str) -> bool {
    !p.is_empty() && Path::new(p).components().all(|c| matches!(c, Component::Normal(_)))
}

/// Reads the file a manifest key names. `None` (and an error) if it cannot be used.
fn file_of(r: &mut Report, dir: &Path, key: &str, rel: &str) -> Option<Vec<u8>> {
    if !safe_rel(rel) {
        r.error(key, format!("\"{rel}\" must be a relative path inside the pack"));
        return None;
    }
    fs::read(dir.join(rel)).map_err(|e| r.error(key, format!("cannot read \"{rel}\": {e}"))).ok()
}

fn check_point(r: &mut Report, wcl: Option<&Wcl>, key: &str, pos: Option<[f32; 3]>) {
    let Some(p) = pos else {
        r.error(&format!("{key}.pos"), "needs [x, y, z] numbers (metres)");
        return;
    };
    let Some(w) = wcl else { return };
    match w.ground(p[0], p[2], p[1] + 6.0) {
        Some(y) if p[1] - y > 50.0 => r.warn(&format!("{key}.pos"), format!("{:.0} m above the ground", p[1] - y)),
        Some(_) => {}
        None if w.ground(p[0], p[2], f32::MAX).is_some() => r.error(&format!("{key}.pos"), "below the ground"),
        None => r.error(&format!("{key}.pos"), "no ground under this point"),
    }
}

fn check_wpk(r: &mut Report, dir: &Path, m: &Value, key: &str) {
    let rel = str_of(m, key);
    if rel.is_empty() {
        return;
    }
    let Some(b) = file_of(r, dir, key, rel) else { return };
    match read_wpk(&b) {
        Err(e) => r.error(key, format!("{rel}: {e}")),
        Ok(i) => {
            if i.textures.len() as u32 > MAX_TEX {
                r.error(key, format!("{} textures, the Switch holds {MAX_TEX}", i.textures.len()));
            }
        }
    }
}

fn check_bgm(r: &mut Report, dir: &Path, m: &Value) {
    let tracks = m.get("tracks").and_then(Value::as_array).map(Vec::as_slice).unwrap_or_default();
    if tracks.is_empty() && str_of(m, "bgm_race").is_empty() {
        r.error("tracks", "a BGM pack needs tracks[] or bgm_race");
    }
    if tracks.len() > MAX_TRACKS {
        r.error("tracks", format!("{} tracks, the game reads {MAX_TRACKS}", tracks.len()));
    }
    let mut audio = |key: String, rel: &str| {
        let ext = Path::new(rel).extension().and_then(|e| e.to_str()).unwrap_or("").to_ascii_lowercase();
        if !["ogg", "flac", "mp3", "wav"].contains(&ext.as_str()) {
            r.error(&key, format!("\"{rel}\" is not .ogg, .flac, .mp3 or .wav"));
        } else if !safe_rel(rel) || !dir.join(rel).is_file() {
            r.error(&key, format!("file \"{rel}\" is not in the pack"));
        }
    };
    for (i, t) in tracks.iter().enumerate() {
        audio(format!("tracks[{i}].file"), str_of(t, "file"));
    }
    if !str_of(m, "bgm_race").is_empty() {
        audio("bgm_race".into(), str_of(m, "bgm_race"));
    }
}

/// A map or a track: a pack with its own road (`wcl`).
fn check_world(r: &mut Report, dir: &Path, m: &Value, is_course: bool) {
    if str_of(m, "wpk_day").is_empty() && str_of(m, "wpk").is_empty() {
        r.error("wpk_day", "missing: the pack has collision but nothing to draw");
    }
    for key in ["wpk_day", "wpk", "wpk_night", "sky_day", "sky", "sky_night"] {
        check_wpk(r, dir, m, key);
    }
    let wcl = file_of(r, dir, "wcl", str_of(m, "wcl"))
        .and_then(|b| Wcl::read(&b).map_err(|e| r.error("wcl", e)).ok());

    if let Some(fog) = m.get("fog") {
        let num = |k: &str| fog.get(k).and_then(Value::as_f64);
        if !matches!((num("near"), num("far")), (Some(n), Some(f)) if n >= 0.0 && f > n) {
            r.error("fog", "needs near and far in metres, far beyond near");
        }
        if !vec3(fog.get("color")).is_some_and(|c| c.iter().all(|v| (0.0..=1.0).contains(v))) {
            r.error("fog.color", "needs [r, g, b], each 0..1");
        }
    }

    let mm = str_of(m, "minimap");
    if !mm.is_empty() {
        file_of(r, dir, "minimap", mm);
    }
    if let Some(v) = m.get("minimap_bounds") {
        let b: Vec<f64> = v.as_array().map(|a| a.iter().filter_map(Value::as_f64).collect()).unwrap_or_default();
        if b.len() != 4 || b[0] >= b[2] || b[1] >= b[3] {
            r.error("minimap_bounds", "needs [min_x, min_z, max_x, max_z] with min below max");
        }
    }

    let spawns = m.get("spawns").and_then(Value::as_array).map(Vec::as_slice).unwrap_or_default();
    if spawns.is_empty() {
        r.warn("spawns", "none: the car starts at [0, 2, 0]");
        check_point(r, wcl.as_ref(), "spawns(default)", Some([0.0, 2.0, 0.0]));
    }
    if spawns.len() > MAX_SPAWNS {
        r.error("spawns", format!("{} spawns, the game reads {MAX_SPAWNS}", spawns.len()));
    }
    for (i, s) in spawns.iter().enumerate() {
        check_point(r, wcl.as_ref(), &format!("spawns[{i}]"), vec3(s.get("pos")));
    }

    if !is_course {
        return;
    }
    let Some(track) = m.get("track") else {
        r.error("track", "a track needs track.gates");
        return;
    };
    let laps = track.get("laps").and_then(Value::as_i64).unwrap_or(0);
    if !(0..=20).contains(&laps) {
        r.error("track.laps", "must be 0..20 (0 = point to point)");
    }
    let gates = track.get("gates").and_then(Value::as_array).map(Vec::as_slice).unwrap_or_default();
    if !(2..=MAX_GATES).contains(&gates.len()) {
        r.error("track.gates", format!("needs 2..{MAX_GATES} gates, has {}", gates.len()));
    }
    for (i, g) in gates.iter().enumerate() {
        let key = format!("track.gates[{i}]");
        check_point(r, wcl.as_ref(), &key, vec3(g.get("pos")));
        if g.get("width").and_then(Value::as_f64).is_some_and(|w| w <= 0.5) {
            r.error(&format!("{key}.width"), "must be more than 0.5 m");
        }
    }
}

/// A Tier A route: a stretch of a stock city's road.
fn check_route(r: &mut Report, m: &Value) {
    if !["tokyo", "osaka", "oosaka", "hakone", "nagoya", "fukuoka"].contains(&str_of(m, "city")) {
        r.error("city", "must be tokyo, osaka, hakone, nagoya or fukuoka");
    }
    if !m.get("area_id").and_then(Value::as_i64).is_some_and(|a| (1..=73).contains(&a)) {
        r.error("area_id", "must be 1..73");
    }
    if !m.get("length_m").and_then(Value::as_f64).is_some_and(|l| l > 100.0) {
        r.error("length_m", "must be more than 100");
    }
}

/// Checks an unpacked pack folder.
pub fn validate_dir(dir: &Path) -> Vec<Issue> {
    match load_manifest(dir) {
        Ok(m) => validate_manifest(dir, &m),
        Err(e) => vec![Issue { error: true, key: "manifest.json".into(), msg: e }],
    }
}

pub fn load_manifest(dir: &Path) -> Result<Value, String> {
    let text = fs::read_to_string(dir.join("manifest.json")).map_err(|e| e.to_string())?;
    match serde_json::from_str::<Value>(&text) {
        Ok(m) if m.is_object() => Ok(m),
        Ok(_) => Err("must be a JSON object".into()),
        Err(e) => Err(e.to_string()),
    }
}

/// Checks a manifest against the files in `dir` (the manifest need not be saved yet).
pub fn validate_manifest(dir: &Path, m: &Value) -> Vec<Issue> {
    let mut r = Report::default();
    // src/dlc.c copies these into fixed buffers and cuts what does not fit
    for (key, max) in [("id", 63), ("name", 63), ("author", 47), ("version", 23), ("description", 159)] {
        if str_of(m, key).len() > max {
            r.warn(key, format!("longer than {max} bytes, the game cuts it"));
        }
    }
    let id = str_of(m, "id");
    if id.is_empty() || !id.chars().all(|c| c.is_ascii_alphanumeric() || c == '_' || c == '-') {
        r.error("id", "needs letters, digits, _ or - only");
    }
    if str_of(m, "name").is_empty() {
        r.warn("name", "missing");
    }
    let has_wcl = !str_of(m, "wcl").is_empty();
    match str_of(m, "type") {
        "bgm" | "audio" | "music" => check_bgm(&mut r, dir, m),
        "map" | "maps" | "freeroam" => check_world(&mut r, dir, m, false),
        "course" | "courses" | "route" | "routes" | "track" | "tracks" => {
            if has_wcl {
                check_world(&mut r, dir, m, true)
            } else {
                check_route(&mut r, m)
            }
        }
        "cars" | "car" | "story" | "mode" | "modes" => r.warn("type", "the game does not load this pack type yet"),
        t => r.error("type", format!("unknown type \"{t}\" (map, course or bgm)")),
    }
    r.0
}

// ---------- archives ----------

/// Unzips a `.F3DLC` into `dest`. Entries that would leave `dest` are refused.
pub fn unpack(pack: &Path, dest: &Path) -> io::Result<()> {
    let mut z = zip::ZipArchive::new(fs::File::open(pack)?)?;
    for i in 0..z.len() {
        let mut e = z.by_index(i)?;
        let Some(rel) = e.enclosed_name() else {
            return Err(io::Error::other(format!("unsafe path in archive: {}", e.name())));
        };
        let out = dest.join(rel);
        if e.is_dir() {
            fs::create_dir_all(out)?;
        } else {
            fs::create_dir_all(out.parent().unwrap_or(dest))?;
            io::copy(&mut e, &mut fs::File::create(out)?)?;
        }
    }
    Ok(())
}

/// The folder with `manifest.json`: `root` itself, or its only sub-folder.
pub fn pack_root(root: &Path) -> PathBuf {
    if !root.join("manifest.json").is_file() {
        if let Ok(rd) = fs::read_dir(root) {
            let dirs: Vec<_> = rd.filter_map(Result::ok).map(|e| e.path()).filter(|p| p.join("manifest.json").is_file()).collect();
            if let [one] = dirs.as_slice() {
                return one.clone();
            }
        }
    }
    root.to_path_buf()
}

/// Checks a pack folder or a `.F3DLC` file.
pub fn validate(path: &Path) -> io::Result<Vec<Issue>> {
    if path.is_dir() {
        return Ok(validate_dir(&pack_root(path)));
    }
    let tmp = std::env::temp_dir().join(format!("f3dlc-{}-{}", std::process::id(), path.file_stem().unwrap_or_default().to_string_lossy()));
    let _ = fs::remove_dir_all(&tmp);
    let res = unpack(path, &tmp).map(|()| validate_dir(&pack_root(&tmp)));
    let _ = fs::remove_dir_all(&tmp);
    res
}

fn add_tree(z: &mut zip::ZipWriter<fs::File>, dir: &Path, prefix: &str, skip: &Path) -> io::Result<()> {
    let opts = zip::write::SimpleFileOptions::default().compression_method(zip::CompressionMethod::Deflated);
    let mut entries: Vec<_> = fs::read_dir(dir)?.collect::<Result<_, _>>()?;
    entries.sort_by_key(|e| e.file_name());
    for e in entries {
        let name = e.file_name().to_string_lossy().into_owned();
        let path = e.path();
        if name.starts_with('.') || path.canonicalize()? == skip {
            continue;
        }
        let zname = format!("{prefix}/{name}");
        if path.is_dir() {
            add_tree(z, &path, &zname, skip)?;
        } else {
            z.start_file(zname, opts)?;
            let mut buf = Vec::new();
            fs::File::open(path)?.read_to_end(&mut buf)?;
            z.write_all(&buf)?;
        }
    }
    Ok(())
}

/// Zips a pack folder as `<id>/...`, the layout the game extracts.
pub fn pack(dir: &Path, out: &Path) -> io::Result<()> {
    let m: Value = serde_json::from_str(&fs::read_to_string(dir.join("manifest.json"))?)?;
    let id = str_of(&m, "id");
    if !safe_rel(id) {
        return Err(io::Error::other("manifest id is missing or unsafe"));
    }
    let file = fs::File::create(out)?;
    let skip = out.canonicalize()?;
    let mut z = zip::ZipWriter::new(file);
    add_tree(&mut z, dir, id, &skip)?;
    z.finish()?;
    Ok(())
}

/// Starter manifest for `f3dlc new`. `kind`: map, course (Tier A route), track (Tier B) or bgm.
pub fn starter(kind: &str, id: &str) -> Option<Value> {
    let kind_type = match kind {
        "map" => "map",
        "course" | "track" => "course",
        "bgm" => "bgm",
        _ => return None,
    };
    let mut m = json!({ "id": id, "name": id, "author": "", "version": "1.0.0", "type": kind_type, "description": "" });
    let spawn = json!([{ "name": "Start", "pos": [0.0, 2.0, 0.0], "yaw": 0.0 }]);
    let extra = match kind {
        "map" => json!({ "capabilities": ["freeroam"], "wpk_day": "map.wpk", "wcl": "map.wcl", "kill_y": -20.0, "spawns": spawn }),
        "track" => json!({ "capabilities": ["course"], "wpk_day": "map.wpk", "wcl": "map.wcl", "kill_y": -20.0, "spawns": spawn,
            "track": { "laps": 3, "gates": [
                { "pos": [0.0, 0.0, 0.0], "yaw": 0.0, "width": 16.0 },
                { "pos": [0.0, 0.0, 100.0], "yaw": 0.0, "width": 16.0 }] } }),
        "course" => json!({ "capabilities": ["course"], "city": "tokyo", "area_id": 28, "start_m": 0.0, "length_m": 3000.0,
            "time_of_day": "day", "traffic": "off" }),
        _ => json!({ "tracks": [{ "name": "Track One", "file": "track1.ogg" }] }),
    };
    m.as_object_mut()?.extend(extra.as_object()?.clone());
    Some(m)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn tmp(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("dlc_kit-test-{}-{name}", std::process::id()));
        let _ = fs::remove_dir_all(&d);
        fs::create_dir_all(&d).unwrap();
        d
    }

    /// One 200 m square of ground at y = 0.
    fn wcl() -> Vec<u8> {
        let mut b = b"WCL2".to_vec();
        for v in [2u32, 400.0f32.to_bits(), (-1000.0f32).to_bits(), (-1000.0f32).to_bits(), 1, 1, 40, 48, 128] {
            b.extend(v.to_le_bytes());
        }
        b.resize(48, 0);
        for t in [[-1000.0f32, 0., -1000., 1000., 0., -1000., 1000., 0., 1000.], [-1000., 0., -1000., 1000., 0., 1000., -1000., 0., 1000.]] {
            t.iter().for_each(|v| b.extend(v.to_le_bytes()));
            b.extend(0u32.to_le_bytes());
        }
        b.extend([0, 0, 0, 0]);
        b
    }

    fn empty_wpk() -> Vec<u8> {
        let mut b = b"WPK2".to_vec();
        for v in [0u32, 0, 0, 0, 32, 32, 32] {
            b.extend(v.to_le_bytes());
        }
        b
    }

    fn write(dir: &Path, m: &Value) {
        fs::write(dir.join("manifest.json"), m.to_string()).unwrap();
        fs::write(dir.join("map.wcl"), wcl()).unwrap();
        fs::write(dir.join("map.wpk"), empty_wpk()).unwrap();
    }

    fn keys(dir: &Path) -> Vec<String> {
        validate_dir(dir).into_iter().filter(|i| i.error).map(|i| i.key).collect()
    }

    #[test]
    fn starters_are_valid_and_survive_a_round_trip() {
        for kind in ["map", "track", "course"] {
            let d = tmp(kind);
            let m = starter(kind, "my_pack").unwrap();
            write(&d, &m);
            assert_eq!(validate_dir(&d), [], "{kind}");
            let out = d.with_extension("F3DLC");
            pack(&d, &out).unwrap();
            assert_eq!(validate(&out).unwrap(), [], "{kind} zipped");
            fs::remove_dir_all(&d).unwrap();
            fs::remove_file(&out).unwrap();
        }
    }

    #[test]
    fn broken_values_are_reported_by_key() {
        let d = tmp("broken");
        let mut m = starter("track", "bad id").unwrap();
        m["spawns"][0]["pos"] = json!([500.0, 2.0, 0.0]);
        m["track"]["gates"][1]["pos"] = json!([0.0, -30.0, 0.0]);
        m["wpk_day"] = json!("../map.wpk");
        m["fog"] = json!({ "near": 500.0, "far": 100.0, "color": [2.0, 0.0, 0.0] });
        write(&d, &m);
        assert_eq!(keys(&d), ["id", "wpk_day", "fog", "fog.color", "spawns[0].pos", "track.gates[1].pos"]);
        fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn zip_slip_is_refused() {
        let d = tmp("slip");
        let p = d.join("evil.F3DLC");
        let mut z = zip::ZipWriter::new(fs::File::create(&p).unwrap());
        z.start_file("../escape.txt", zip::write::SimpleFileOptions::default()).unwrap();
        z.finish().unwrap();
        assert!(unpack(&p, &d.join("out")).is_err());
        assert!(!d.join("escape.txt").exists());
        fs::remove_dir_all(&d).unwrap();
    }
}
