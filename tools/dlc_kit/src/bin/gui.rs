//! Fura3DXPlus DLC Kit: manifest form, live validator and a top-down editor for spawns and gates.
#![cfg_attr(windows, windows_subsystem = "windows")]

use dlc_kit::{Issue, Wcl};
use eframe::egui::{self, pos2, vec2, Color32, Pos2, Rect, Stroke};
use serde_json::{json, Value};
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

struct Pack {
    dir: PathBuf,
    manifest: Value,
    wcl: Option<Wcl>,
    map: Option<egui::TextureHandle>,
    issues: Vec<Issue>,
    dirty: bool,
    stale: bool, // issues need a re-check
}

#[derive(Clone, Copy, PartialEq)]
enum Sel {
    Spawn(usize),
    Gate(usize),
}

#[derive(Default)]
struct Kit {
    pack: Option<Pack>,
    sel: Option<Sel>,
    turning: bool,
    status: String,
    new_id: String,
    game: Option<PathBuf>,
    view: Option<Rect>, // where the map was drawn
}

fn open_pack(ctx: &egui::Context, dir: &Path) -> Result<Pack, String> {
    let dir = dlc_kit::pack_root(dir);
    let manifest = dlc_kit::load_manifest(&dir)?;
    let file = |key: &str| manifest.get(key).and_then(Value::as_str).map(|r| dir.join(r));
    let wcl = file("wcl").and_then(|p| fs::read(p).ok()).and_then(|b| Wcl::read(&b).ok());
    let map = file("minimap").and_then(|p| image::open(p).ok()).map(|i| {
        let i = i.to_rgba8();
        let size = [i.width() as usize, i.height() as usize];
        ctx.load_texture("minimap", egui::ColorImage::from_rgba_unmultiplied(size, i.as_raw()), Default::default())
    });
    let issues = dlc_kit::validate_manifest(&dir, &manifest);
    Ok(Pack { dir, manifest, wcl, map, issues, dirty: false, stale: false })
}

/// The world square the minimap image covers, as `render_minimap` in tools/pack_custom_map.py draws it:
/// centre (x, z) and side in metres.
fn world_square(p: &Pack) -> (f32, f32, f32) {
    let b: Vec<f32> = p.manifest["minimap_bounds"]
        .as_array()
        .map(|a| a.iter().filter_map(Value::as_f64).map(|v| v as f32).collect())
        .unwrap_or_default();
    let b = match (b.as_slice(), &p.wcl) {
        ([a, b, c, d], _) => [*a, *b, *c, *d],
        (_, Some(w)) => w.bounds,
        _ => [-500.0, -500.0, 500.0, 500.0],
    };
    let span = (b[2] - b[0]).max(b[3] - b[1]).max(10.0);
    ((b[0] + b[2]) * 0.5, (b[1] + b[3]) * 0.5, span / 0.9)
}

fn point_mut(m: &mut Value, s: Sel) -> Option<&mut Value> {
    match s {
        Sel::Spawn(i) => m.get_mut("spawns")?.get_mut(i),
        Sel::Gate(i) => m.get_mut("track")?.get_mut("gates")?.get_mut(i),
    }
}

fn points(m: &Value) -> Vec<(Sel, [f32; 3], f32)> {
    let read = |v: &Value| {
        let p: [f32; 3] = std::array::from_fn(|i| v["pos"][i].as_f64().unwrap_or(0.0) as f32);
        (p, v["yaw"].as_f64().unwrap_or(0.0) as f32)
    };
    let list = |v: &Value| v.as_array().cloned().unwrap_or_default();
    let spawns = list(&m["spawns"]).iter().enumerate().map(|(i, v)| (Sel::Spawn(i), read(v))).collect::<Vec<_>>();
    let gates = list(&m["track"]["gates"]).iter().enumerate().map(|(i, v)| (Sel::Gate(i), read(v))).collect::<Vec<_>>();
    gates.into_iter().chain(spawns).map(|(s, (p, y))| (s, p, y)).collect()
}

fn round2(v: f32) -> f64 {
    (v as f64 * 100.0).round() / 100.0
}

/// Moves a point, keeping it on the ground (the level it was on, where roads cross).
fn move_to(p: &mut Pack, s: Sel, x: f32, z: f32) {
    let Some(v) = point_mut(&mut p.manifest, s) else { return };
    let old = v["pos"][1].as_f64().unwrap_or(0.0) as f32;
    let y = p.wcl.as_ref().and_then(|w| w.ground(x, z, old + 6.0).or_else(|| w.ground(x, z, f32::MAX))).unwrap_or(old);
    v["pos"] = json!([round2(x), round2(y), round2(z)]);
}

/// Adds a spawn or a gate after the selected one.
fn add_point(m: &mut Value, gate: bool, at: (f32, f32), sel: Option<Sel>) -> Option<Sel> {
    let list = if gate {
        let track = m.as_object_mut()?.entry("track").or_insert_with(|| json!({ "laps": 3, "gates": [] }));
        track.as_object_mut()?.entry("gates").or_insert_with(|| json!([]))
    } else {
        m.as_object_mut()?.entry("spawns").or_insert_with(|| json!([]))
    };
    let list = list.as_array_mut()?;
    let i = match sel {
        Some(Sel::Gate(i)) if gate => i + 1,
        Some(Sel::Spawn(i)) if !gate => i + 1,
        _ => list.len(),
    }
    .min(list.len());
    let pos = json!([round2(at.0), 0.0, round2(at.1)]);
    let v = if gate {
        json!({ "pos": pos, "yaw": 0.0, "width": 16.0 })
    } else {
        json!({ "name": format!("Spawn {}", list.len() + 1), "pos": pos, "yaw": 0.0 })
    };
    list.insert(i, v);
    Some(if gate { Sel::Gate(i) } else { Sel::Spawn(i) })
}

fn remove_point(m: &mut Value, s: Sel) {
    let (list, i) = match s {
        Sel::Spawn(i) => (m.get_mut("spawns"), i),
        Sel::Gate(i) => (m.get_mut("track").and_then(|t| t.get_mut("gates")), i),
    };
    if let Some(a) = list.and_then(Value::as_array_mut) {
        if i < a.len() {
            a.remove(i);
        }
    }
}

/// A form for any manifest value, so every pack type and key can be edited. True if changed.
fn form(ui: &mut egui::Ui, key: &str, v: &mut Value) -> bool {
    let choices: &[&str] = match key {
        "city" => &["tokyo", "osaka", "hakone", "nagoya", "fukuoka"],
        "time_of_day" => &["day", "night"],
        "traffic" => &["off", "on"],
        _ => &[],
    };
    let mut changed = false;
    match v {
        Value::Object(o) => {
            for (k, v) in o.iter_mut() {
                changed |= form(ui, k, v);
            }
        }
        Value::Array(a) if a.iter().all(Value::is_number) => {
            ui.horizontal(|ui| {
                ui.label(key);
                a.iter_mut().for_each(|v| changed |= number(ui, v));
            });
        }
        Value::Array(a) => {
            egui::CollapsingHeader::new(format!("{key} ({})", a.len())).id_salt(key).show(ui, |ui| {
                for (i, v) in a.iter_mut().enumerate() {
                    ui.push_id(i, |ui| {
                        ui.separator();
                        changed |= form(ui, key, v);
                    });
                }
            });
        }
        Value::String(s) => {
            ui.horizontal(|ui| {
                ui.label(key);
                if choices.is_empty() {
                    changed |= ui.text_edit_singleline(s).changed();
                } else {
                    egui::ComboBox::from_id_salt(key).selected_text(s.clone()).show_ui(ui, |ui| {
                        for c in choices {
                            changed |= ui.selectable_value(s, c.to_string(), *c).changed();
                        }
                    });
                }
            });
        }
        Value::Number(_) => {
            ui.horizontal(|ui| {
                ui.label(key);
                changed |= number(ui, v);
            });
        }
        Value::Bool(b) => changed |= ui.checkbox(b, key).changed(),
        Value::Null => {}
    }
    changed
}

fn number(ui: &mut egui::Ui, v: &mut Value) -> bool {
    let int = v.is_i64() || v.is_u64();
    let mut n = v.as_f64().unwrap_or(0.0);
    let changed = ui.add(egui::DragValue::new(&mut n).speed(if int { 1.0 } else { 0.1 })).changed();
    if changed {
        *v = if int { json!(n.round() as i64) } else { json!((n * 100.0).round() / 100.0) };
    }
    changed
}

/// Copies audio files into a BGM pack and lists them; the starter's placeholder track goes.
fn add_tracks(dir: &Path, m: &mut Value, files: &[PathBuf]) -> Result<usize, String> {
    let list = m.as_object_mut().ok_or("bad manifest")?.entry("tracks").or_insert_with(|| json!([]));
    let list = list.as_array_mut().ok_or("tracks is not a list")?;
    list.retain(|t| t["file"].as_str().is_some_and(|f| dir.join(f).is_file()));
    for f in files {
        let name = f.file_name().and_then(|n| n.to_str()).ok_or("bad file name")?;
        let to = dir.join(name);
        if !to.exists() {
            fs::copy(f, &to).map_err(|e| format!("{name}: {e}"))?;
        }
        if !list.iter().any(|t| t["file"] == name) {
            list.push(json!({ "name": f.file_stem().and_then(|s| s.to_str()).unwrap_or(name), "file": name }));
        }
    }
    Ok(files.len())
}

fn copy_tree(from: &Path, to: &Path) -> std::io::Result<()> {
    fs::create_dir_all(to)?;
    for e in fs::read_dir(from)? {
        let e = e?;
        if e.file_type()?.is_dir() {
            copy_tree(&e.path(), &to.join(e.file_name()))?;
        } else {
            fs::copy(e.path(), to.join(e.file_name()))?;
        }
    }
    Ok(())
}

/// Starts the game with a DLC folder that holds only this pack, so nothing in the real one is touched.
fn test_in_game(game: &Path, p: &Pack) -> Result<(), String> {
    let kind = p.manifest["type"].as_str().unwrap_or("");
    let hook = match kind {
        "map" => ("MT3DX_FR_MAP", "5"),
        "course" => ("MT3DX_COURSE", "0"),
        _ => return Err("only maps and courses can be driven".into()),
    };
    let e = |e: std::io::Error| e.to_string();
    let id = p.manifest["id"].as_str().unwrap_or("pack");
    let dlc = std::env::temp_dir().join("f3dlc-test");
    let _ = fs::remove_dir_all(&dlc);
    copy_tree(&p.dir, &dlc.join(if id.chars().all(|c| c.is_ascii_alphanumeric() || c == '_' || c == '-') { id } else { "pack" })).map_err(e)?;
    let home = game.parent().ok_or("bad game path")?;
    Command::new(game)
        .current_dir(home)
        .args(["../data", "--save", "../save"])
        .env("MT3DX_DLC_DIR", &dlc)
        .env("MT3DX_GOTO", "60") // MENU_FREEROAM
        .env(hook.0, hook.1)
        .env("MT3DX_AUDIO", "1")
        .spawn()
        .map_err(e)?;
    Ok(())
}

fn default_game() -> Option<PathBuf> {
    let exe = if cfg!(windows) { "output/windows/Fura3DXPlus.exe" } else { "output/linux/Fura3DXPlus" };
    let starts = [std::env::current_dir().ok(), std::env::current_exe().ok()];
    starts.iter().flatten().flat_map(|s| s.ancestors()).map(|a| a.join(exe)).find(|g| g.is_file())
}

impl Kit {
    fn open(&mut self, ctx: &egui::Context, dir: &Path) {
        match open_pack(ctx, dir) {
            Ok(p) => {
                self.status = format!("opened {}", p.dir.display());
                self.pack = Some(p);
                self.sel = None;
            }
            Err(e) => self.status = format!("cannot open {}: {e}", dir.display()),
        }
    }

    fn save(&mut self) -> bool {
        let Some(p) = &mut self.pack else { return false };
        let res = serde_json::to_string_pretty(&p.manifest)
            .map_err(|e| e.to_string())
            .and_then(|s| {
                let tmp = p.dir.join("manifest.json.tmp");
                fs::write(&tmp, s + "\n").and_then(|()| fs::rename(&tmp, p.dir.join("manifest.json"))).map_err(|e| e.to_string())
            });
        match res {
            Ok(()) => {
                p.dirty = false;
                self.status = "saved".into();
                true
            }
            Err(e) => {
                self.status = format!("save failed: {e}");
                false
            }
        }
    }

    fn toolbar(&mut self, ui: &mut egui::Ui) {
        let ctx = ui.ctx().clone();
        // opening another pack would drop unsaved edits
        let clean = !self.pack.as_ref().is_some_and(|p| p.dirty);
        ui.add_enabled_ui(clean, |ui| {
            if ui.button("Open folder").clicked() {
                if let Some(d) = rfd::FileDialog::new().pick_folder() {
                    self.open(&ctx, &d);
                }
            }
            if ui.button("Open .F3DLC").clicked() {
                if let Some(f) = rfd::FileDialog::new().add_filter("F3DLC", &["F3DLC", "f3dlc"]).pick_file() {
                    if let Some(d) = rfd::FileDialog::new().set_title("Unpack into an empty folder").pick_folder() {
                        if fs::read_dir(&d).is_ok_and(|mut r| r.next().is_none()) {
                            match dlc_kit::unpack(&f, &d) {
                                Ok(()) => self.open(&ctx, &d),
                                Err(e) => self.status = e.to_string(),
                            }
                        } else {
                            self.status = "that folder is not empty".into();
                        }
                    }
                }
            }
            ui.menu_button("New", |ui| {
                ui.label("id");
                ui.text_edit_singleline(&mut self.new_id);
                for kind in ["map", "track", "course", "bgm"] {
                    if ui.button(kind).clicked() {
                        ui.close_menu();
                        self.new_pack(&ctx, kind);
                    }
                }
            });
        });
        if self.pack.is_none() {
            return;
        }
        ui.separator();
        if ui.button("Save").clicked() {
            self.save();
        }
        if ui.add_enabled(!clean, egui::Button::new("Revert")).clicked() {
            if let Some(dir) = self.pack.as_ref().map(|p| p.dir.clone()) {
                self.open(&ctx, &dir);
            }
        }
        let kind = self.pack.as_ref().map(|p| p.manifest["type"].as_str().unwrap_or("").to_string()).unwrap_or_default();
        let has_road = self.pack.as_ref().is_some_and(|p| p.manifest.get("wcl").is_some());
        if (kind == "map" || has_road) && ui.button("Import mesh…").clicked() {
            if let Some(f) = rfd::FileDialog::new().add_filter("mesh", &["glb", "obj"]).pick_file() {
                self.import(&ctx, &f);
            }
        }
        if kind == "bgm" && ui.button("Add music…").clicked() {
            if let Some(files) = rfd::FileDialog::new().add_filter("audio", &["ogg", "flac", "mp3", "wav"]).pick_files() {
                self.add_music(&files);
            }
        }
        if ui.button("Pack…").clicked() && self.save() {
            self.export();
        }
        if ui.button("Test in game").clicked() && self.save() {
            if !self.game.as_ref().is_some_and(|g| g.is_file()) {
                self.game = rfd::FileDialog::new().set_title("Pick the Fura3DXPlus program").pick_file();
            }
            if let (Some(g), Some(p)) = (&self.game, &self.pack) {
                self.status = match test_in_game(g, p) {
                    Ok(()) => "game started: press START at the title".into(),
                    Err(e) => e,
                };
            }
        }
    }

    fn new_pack(&mut self, ctx: &egui::Context, kind: &str) {
        let id = self.new_id.trim().to_string();
        if id.is_empty() || !id.chars().all(|c| c.is_ascii_alphanumeric() || c == '_' || c == '-') {
            self.status = "give the pack an id first (letters, digits, _ or -)".into();
            return;
        }
        let Some(parent) = rfd::FileDialog::new().set_title("Create the pack folder in").pick_folder() else { return };
        let dir = parent.join(&id);
        if dir.join("manifest.json").exists() {
            self.status = format!("{} already holds a pack", dir.display());
            return;
        }
        let Some(m) = dlc_kit::starter(kind, &id) else { return };
        let res = fs::create_dir_all(&dir).and_then(|()| fs::write(dir.join("manifest.json"), format!("{m:#}\n")));
        match res {
            Ok(()) => self.open(ctx, &dir),
            Err(e) => self.status = e.to_string(),
        }
    }

    fn import(&mut self, ctx: &egui::Context, mesh: &Path) {
        let Some(p) = &mut self.pack else { return };
        // shortcut: the window waits while a mesh is built; a thread when big maps make that annoying
        match dlc_kit::mesh::import(&p.dir, mesh, &mut p.manifest, 200.0, 40.0) {
            Ok(done) => {
                let dir = p.dir.clone();
                if self.save() {
                    self.open(ctx, &dir);
                    self.status = done;
                }
            }
            Err(e) => self.status = e,
        }
    }

    fn add_music(&mut self, files: &[PathBuf]) {
        let Some(p) = &mut self.pack else { return };
        self.status = match add_tracks(&p.dir, &mut p.manifest, files) {
            Ok(n) => format!("added {n} tracks"),
            Err(e) => e,
        };
        p.dirty = true;
        p.stale = true;
    }

    /// The BGM pack's track list: names, order, removal.
    fn track_list(&mut self, ui: &mut egui::Ui) {
        let Some(p) = &mut self.pack else { return };
        let Some(tracks) = p.manifest.get_mut("tracks").and_then(Value::as_array_mut) else {
            ui.label("No tracks: use Add music.");
            return;
        };
        let (mut up, mut remove, mut changed) = (None, None, false);
        let n = tracks.len();
        egui::ScrollArea::vertical().show(ui, |ui| {
            for (i, t) in tracks.iter_mut().enumerate() {
                ui.horizontal(|ui| {
                    if ui.add_enabled(i > 0, egui::Button::new("⏶")).clicked() {
                        up = Some(i);
                    }
                    if ui.add_enabled(i + 1 < n, egui::Button::new("⏷")).clicked() {
                        up = Some(i + 1);
                    }
                    if ui.button("Remove").clicked() {
                        remove = Some(i);
                    }
                    let mut name = t["name"].as_str().unwrap_or("").to_string();
                    if ui.text_edit_singleline(&mut name).changed() {
                        t["name"] = json!(name);
                        changed = true;
                    }
                    ui.label(t["file"].as_str().unwrap_or(""));
                });
            }
        });
        if let Some(i) = up {
            tracks.swap(i - 1, i);
        }
        if let Some(i) = remove {
            tracks.remove(i);
        }
        if changed || up.is_some() || remove.is_some() {
            p.dirty = true;
            p.stale = true;
        }
    }

    fn export(&mut self) {
        let Some(p) = &self.pack else { return };
        if dlc_kit::has_errors(&p.issues) {
            self.status = "fix the errors first".into();
            return;
        }
        let name = format!("{}.F3DLC", p.manifest["id"].as_str().unwrap_or("pack"));
        if let Some(out) = rfd::FileDialog::new().set_file_name(name).save_file() {
            self.status = match dlc_kit::pack(&p.dir, &out) {
                Ok(()) => format!("wrote {}", out.display()),
                Err(e) => e.to_string(),
            };
        }
    }

    fn map_view(&mut self, ui: &mut egui::Ui) {
        let Some(p) = &mut self.pack else { return };
        if p.manifest.get("wcl").is_none() {
            ui.label("No map in this pack: edit it with the form on the left.");
            return;
        }
        let (cx, cz, side) = world_square(p);
        let mut changed = false;
        ui.horizontal(|ui| {
            for (label, gate) in [("+ spawn", false), ("+ gate", true)] {
                if (!gate || p.manifest["type"] == "course") && ui.button(label).clicked() {
                    self.sel = add_point(&mut p.manifest, gate, (cx, cz), self.sel);
                    if let Some(s) = self.sel {
                        move_to(p, s, cx, cz);
                    }
                    changed = true;
                }
            }
            if ui.add_enabled(self.sel.is_some(), egui::Button::new("Delete")).clicked() {
                if let Some(s) = self.sel.take() {
                    remove_point(&mut p.manifest, s);
                    changed = true;
                }
            }
            ui.label("Drag a point to move it, drag its arrow tip to turn it.");
        });

        let len = ui.available_width().min(ui.available_height()).max(100.0);
        let (rect, resp) = ui.allocate_exact_size(vec2(len, len), egui::Sense::click_and_drag());
        self.view = Some(rect);
        let paint = ui.painter_at(rect);
        paint.rect_filled(rect, 0.0, Color32::from_rgb(14, 18, 26));
        if let Some(t) = &p.map {
            paint.image(t.id(), rect, Rect::from_min_max(pos2(0.0, 0.0), pos2(1.0, 1.0)), Color32::WHITE);
        }
        // as seen from above: x to the right, z down the screen (as minimap.png is drawn)
        let scale = len / side;
        let to_screen = |x: f32, z: f32| rect.center() + vec2((x - cx) * scale, (z - cz) * scale);
        let to_world = |s: Pos2| (cx + (s.x - rect.center().x) / scale, cz + (s.y - rect.center().y) / scale);
        // a point off the picture (a starter gate after an import) waits at its edge, to be dragged in
        let pin = |x: f32, z: f32| rect.shrink(8.0).clamp(to_screen(x, z));
        let tip = |at: Pos2, yaw: f32| at + 24.0 * vec2(yaw.to_radians().sin(), yaw.to_radians().cos());

        let pts = points(&p.manifest);
        if resp.drag_started() || resp.clicked() {
            if let Some(m) = ui.input(|i| i.pointer.press_origin()).or(resp.interact_pointer_pos()) {
                let near = |a: Pos2| a.distance(m) < 10.0;
                self.turning = false;
                if let Some((s, ..)) = pts.iter().find(|(s, q, yaw)| self.sel == Some(*s) && near(tip(pin(q[0], q[2]), *yaw))) {
                    self.sel = Some(*s);
                    self.turning = true;
                } else {
                    self.sel = pts.iter().rev().find(|(_, q, _)| near(pin(q[0], q[2]))).map(|(s, ..)| *s);
                }
            }
        }
        if resp.dragged() {
            if let (Some(s), Some(m)) = (self.sel, resp.interact_pointer_pos()) {
                if self.turning {
                    if let Some((_, q, _)) = pts.iter().find(|(o, ..)| *o == s) {
                        let d = m - pin(q[0], q[2]);
                        if let Some(v) = point_mut(&mut p.manifest, s) {
                            v["yaw"] = json!((d.x.atan2(d.y).to_degrees() * 10.0).round() as f64 / 10.0);
                            changed = true;
                        }
                    }
                } else {
                    let (x, z) = to_world(m);
                    move_to(p, s, x, z);
                    changed = true;
                }
            }
        }

        for (s, q, yaw) in points(&p.manifest) {
            let at = pin(q[0], q[2]);
            let on = self.sel == Some(s);
            let (color, text) = match s {
                Sel::Spawn(i) => (Color32::from_rgb(90, 220, 120), format!("S{}", i + 1)),
                Sel::Gate(i) => (Color32::from_rgb(255, 160, 40), format!("G{i}")),
            };
            let color = if on { Color32::WHITE } else { color };
            if let Sel::Gate(i) = s {
                let w = p.manifest["track"]["gates"][i]["width"].as_f64().unwrap_or(16.0) as f32;
                let half = 0.5 * w * scale * vec2(yaw.to_radians().cos(), -yaw.to_radians().sin());
                paint.line_segment([at - half, at + half], Stroke::new(3.0_f32, color));
            }
            paint.circle_filled(at, 5.0, color);
            paint.line_segment([at, tip(at, yaw)], Stroke::new(2.0_f32, color));
            paint.circle_stroke(tip(at, yaw), 3.0, Stroke::new(1.5_f32, color));
            paint.text(at + vec2(7.0, 4.0), egui::Align2::LEFT_TOP, text, egui::FontId::proportional(12.0), color);
        }
        if changed {
            p.dirty = true;
            p.stale = true;
        }
    }
}

impl eframe::App for Kit {
    fn update(&mut self, ctx: &egui::Context, _: &mut eframe::Frame) {
        egui::TopBottomPanel::top("bar").show(ctx, |ui| {
            ui.horizontal(|ui| self.toolbar(ui));
            ui.label(&self.status);
        });
        if let Some(p) = &mut self.pack {
            egui::TopBottomPanel::bottom("issues").resizable(true).default_height(110.0).show(ctx, |ui| {
                egui::ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
                    if p.issues.is_empty() {
                        ui.colored_label(Color32::from_rgb(90, 220, 120), "The pack passes all checks.");
                    }
                    for i in &p.issues {
                        let c = if i.error { Color32::from_rgb(255, 110, 100) } else { Color32::from_rgb(240, 200, 90) };
                        ui.colored_label(c, i.to_string());
                    }
                });
            });
            egui::SidePanel::left("form").default_width(320.0).show(ctx, |ui| {
                egui::ScrollArea::vertical().auto_shrink(false).show(ui, |ui| {
                    let mut changed = form(ui, "manifest", &mut p.manifest);
                    if p.manifest.get("wcl").is_some() && p.manifest.get("fog").is_none() && ui.button("+ fog").clicked() {
                        p.manifest["fog"] = json!({ "near": 50.0, "far": 2000.0, "color": [0.6, 0.75, 0.8] });
                        changed = true;
                    }
                    if changed {
                        p.dirty = true;
                        p.stale = true;
                    }
                });
            });
        }
        egui::CentralPanel::default().show(ctx, |ui| {
            if self.pack.as_ref().is_some_and(|p| p.manifest["type"] == "bgm") {
                self.track_list(ui);
            } else {
                self.map_view(ui);
            }
        });
        // checking reads the pack's files: not while something is being dragged
        if let Some(p) = &mut self.pack {
            if p.stale && !ctx.input(|i| i.pointer.any_down()) {
                p.issues = dlc_kit::validate_manifest(&p.dir, &p.manifest);
                p.stale = false;
                ctx.request_repaint();
            }
        }
    }
}

fn main() -> eframe::Result {
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default().with_inner_size([1100.0, 720.0]).with_title("Fura3DXPlus DLC Kit"),
        ..Default::default()
    };
    let arg = std::env::args().nth(1).map(PathBuf::from);
    eframe::run_native(
        "Fura3DXPlus DLC Kit",
        options,
        Box::new(move |cc| {
            let mut kit = Kit { game: default_game(), ..Default::default() };
            if let Some(dir) = arg {
                kit.open(&cc.egui_ctx, &dir);
            }
            Ok(Box::new(kit))
        }),
    )
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn points_are_added_after_the_selection_and_removed() {
        let mut m = dlc_kit::starter("track", "t").unwrap();
        let s = add_point(&mut m, true, (5.0, 6.0), Some(Sel::Gate(0))).unwrap();
        assert!(s == Sel::Gate(1));
        assert_eq!(m["track"]["gates"][1]["pos"], json!([5.0, 0.0, 6.0]));
        remove_point(&mut m, s);
        assert_eq!(m, dlc_kit::starter("track", "t").unwrap());
    }

    #[test]
    fn dragging_a_spawn_moves_it_and_its_arrow_turns_it() {
        let mut manifest = dlc_kit::starter("map", "t").unwrap();
        manifest["minimap_bounds"] = json!([-90.0, -90.0, 90.0, 90.0]); // a 200 m square on screen
        let pack = Pack { dir: PathBuf::new(), manifest, wcl: None, map: None, issues: Vec::new(), dirty: false, stale: false };
        let mut kit = Kit { pack: Some(pack), ..Default::default() };
        let ctx = egui::Context::default();
        let frame = |kit: &mut Kit, events: Vec<egui::Event>| {
            let input = egui::RawInput { screen_rect: Some(Rect::from_min_size(Pos2::ZERO, vec2(800.0, 600.0))), events, ..Default::default() };
            let _ = ctx.run(input, |ctx| {
                egui::CentralPanel::default().show(ctx, |ui| kit.map_view(ui));
            });
        };
        frame(&mut kit, vec![]);
        let rect = kit.view.unwrap();
        let px = rect.width() / 200.0; // pixels a metre
        let button = |pos, pressed| egui::Event::PointerButton { pos, button: egui::PointerButton::Primary, pressed, modifiers: Default::default() };
        let drag = |kit: &mut Kit, from: Pos2, to: Pos2| {
            frame(kit, vec![egui::Event::PointerMoved(from), button(from, true)]);
            frame(kit, vec![egui::Event::PointerMoved(to)]);
            frame(kit, vec![button(to, false)]);
        };
        // 30 m right and 20 m up from the centre: up the screen is -z
        let to = rect.center() + vec2(30.0 * px, -20.0 * px);
        drag(&mut kit, rect.center(), to);
        let spawn = |kit: &Kit| kit.pack.as_ref().unwrap().manifest["spawns"][0].clone();
        assert!((spawn(&kit)["pos"][0].as_f64().unwrap() - 30.0).abs() < 0.5, "{}", spawn(&kit));
        assert!((spawn(&kit)["pos"][2].as_f64().unwrap() + 20.0).abs() < 0.5, "{}", spawn(&kit));
        // the arrow points down (yaw 0, +z): drag its tip to the right (yaw 90, +x)
        drag(&mut kit, to + vec2(0.0, 24.0), to + vec2(40.0, 0.0));
        assert!((spawn(&kit)["yaw"].as_f64().unwrap() - 90.0).abs() < 1.0, "{}", spawn(&kit));
        assert!(kit.pack.unwrap().dirty);
    }

    #[test]
    fn music_is_copied_and_listed_once() {
        let d = std::env::temp_dir().join(format!("dlc_kit-bgm-{}", std::process::id()));
        fs::create_dir_all(d.join("src")).unwrap();
        fs::write(d.join("src/one.ogg"), "x").unwrap();
        let mut m = dlc_kit::starter("bgm", "b").unwrap();
        add_tracks(&d, &mut m, &[d.join("src/one.ogg")]).unwrap();
        add_tracks(&d, &mut m, &[d.join("src/one.ogg")]).unwrap();
        assert_eq!(m["tracks"], json!([{ "name": "one", "file": "one.ogg" }]));
        assert!(!dlc_kit::has_errors(&dlc_kit::validate_manifest(&d, &m)));
        fs::remove_dir_all(&d).unwrap();
    }
}
