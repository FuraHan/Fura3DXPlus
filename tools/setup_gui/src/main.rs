#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

use eframe::egui::{self, Color32, CornerRadius, Margin, RichText, Stroke, Vec2};
use serde::Deserialize;
use std::io::{BufRead, BufReader};
use std::path::{Path, PathBuf};
use std::process::{Child, Command, Stdio};
use std::sync::mpsc::{self, Receiver};
use std::sync::{Arc, Mutex};
use std::thread;

const APP_VERSION: &str = "v1.4.2";

// Dark arcade color palette
const BG_ROOT: Color32 = Color32::from_rgb(0x12, 0x15, 0x1C);
const BG_CARD: Color32 = Color32::from_rgb(0x1B, 0x20, 0x2B);
const BG_INPUT: Color32 = Color32::from_rgb(0x14, 0x18, 0x21);
const BG_LOG: Color32 = Color32::from_rgb(0x0D, 0x10, 0x16);
const BORDER: Color32 = Color32::from_rgb(0x2A, 0x32, 0x42);
const ACCENT: Color32 = Color32::from_rgb(0xF5, 0x9E, 0x0B);
const ACCENT_HOVER: Color32 = Color32::from_rgb(0xFB, 0xBF, 0x24);
const GREEN: Color32 = Color32::from_rgb(0x22, 0xC5, 0x5E);
const CYAN: Color32 = Color32::from_rgb(0x38, 0xBD, 0xF8);
const RED: Color32 = Color32::from_rgb(0xEF, 0x44, 0x44);
const TEXT_MAIN: Color32 = Color32::from_rgb(0xF1, 0xF5, 0xF9);
const TEXT_MUTED: Color32 = Color32::from_rgb(0x94, 0xA3, 0xB8);

#[derive(Clone, Copy, PartialEq, Eq)]
enum Edition {
    Full,
    Lite,
    Mini,
    Micro,
}

impl Edition {
    fn flag(self) -> &'static str {
        match self {
            Edition::Full => "full",
            Edition::Lite => "lite",
            Edition::Mini => "mini",
            Edition::Micro => "micro",
        }
    }
    fn label(self) -> &'static str {
        match self {
            Edition::Full => "FULL",
            Edition::Lite => "LITE",
            Edition::Mini => "MINI",
            Edition::Micro => "MICRO",
        }
    }

    /// Mini and Micro: Android, PS3 and PSP, built with the smaller copy of the data
    fn small(self) -> bool {
        matches!(self, Edition::Mini | Edition::Micro)
    }

    /// where the edition's builds are staged, under the repo root
    fn out_dir(self) -> &'static str {
        match self {
            Edition::Full | Edition::Mini => "output",
            Edition::Lite | Edition::Micro => "output/lite",
        }
    }

    fn bin_name(self) -> &'static str {
        match self {
            Edition::Full => "Fura3DXPlus",
            Edition::Lite => "Fura3DXPlusLite",
            Edition::Mini => "Fura3DXPlus-Mini",
            Edition::Micro => "Fura3DXPlus-Micro",
        }
    }
}

#[derive(Default, Deserialize)]
struct BuildInfo {
    #[serde(default)]
    region: Option<String>,
    #[serde(default)]
    gemballa: Option<serde_json::Value>,
    #[serde(default)]
    source: Option<String>,
    #[serde(default)]
    built: Option<String>,
}

#[derive(Default, Clone)]
struct WorkspaceStatus {
    data_ready: bool,
    data_summary: String,
    data_source: String,
    linux_built: bool,
    windows_built: bool,
    macos_built: bool,
    switch_built: bool,
    android_built: bool,
    ps3_built: bool,
    psp_built: bool,
    has_custom_icon: bool,
}

enum WorkerEvent {
    Log(String),
    Step { cur: usize, total: usize, msg: String },
    Done(i32),
}

struct SetupApp {
    repo_root: Option<PathBuf>,
    python_bin: Option<String>,
    edition: Edition,
    status: WorkspaceStatus,

    // Card 1: Game Data
    data_expanded: bool,
    arcade_dump: String,
    gemballa_dump: String,
    skip_media: bool,
    force_full: bool,

    // Card 2: Target Platforms
    plat_linux: bool,
    plat_windows: bool,
    plat_macos: bool,
    plat_switch: bool,
    plat_android: bool,
    plat_ps3: bool,
    plat_psp: bool,

    // Platform-specific options
    switch_custom_icon: bool,
    switch_icon_path: String,
    android_embed: bool,
    android_vulkan: bool,

    // Mini / Micro: tools/mini.py's cuts
    mini_scenery: &'static str,
    mini_half_cars: bool,
    mini_no_movies: bool,
    mini_soft_roads: bool,
    mini_no_night: bool,
    mini_few_ghosts: bool,
    mini_kbps: u32,

    // Worker & Progress
    running: bool,
    step_cur: usize,
    step_total: usize,
    step_msg: String,
    last_result: Option<(bool, String)>,
    rx: Option<Receiver<WorkerEvent>>,
    active_child: Arc<Mutex<Option<Child>>>,
    log_expanded: bool,
    logs: Vec<String>,
    auto_scroll: bool,
}

fn find_repo_root() -> Option<PathBuf> {
    let mut starts: Vec<PathBuf> = Vec::new();
    if let Ok(cwd) = std::env::current_dir() {
        starts.push(cwd);
    }
    if let Ok(exe) = std::env::current_exe() {
        if let Some(p) = exe.parent() {
            starts.push(p.to_path_buf());
        }
    }
    for start in starts {
        let mut cur = start.as_path();
        for _ in 0..8 {
            if cur.join("setup.py").is_file() && cur.join("build.py").is_file() {
                return Some(cur.to_path_buf());
            }
            match cur.parent() {
                Some(p) => cur = p,
                None => break,
            }
        }
    }
    None
}

fn find_python(root: &Path) -> Option<String> {
    // Prefer project venv if present
    let venv_cands = [
        root.join(".super3dx/venv/Scripts/python.exe"),
        root.join(".super3dx/venv/bin/python3"),
        root.join(".super3dx/venv/bin/python"),
    ];
    for c in &venv_cands {
        if c.is_file() {
            return Some(c.to_string_lossy().into_owned());
        }
    }
    let sys_cands: &[&str] = if cfg!(windows) {
        &["python", "python3", "py"]
    } else {
        &["python3", "python"]
    };
    for &bin in sys_cands {
        let mut cmd = Command::new(bin);
        cmd.arg("--version")
            .stdout(Stdio::null())
            .stderr(Stdio::null());
        #[cfg(windows)]
        {
            use std::os::windows::process::CommandExt;
            cmd.creation_flags(0x08000000);
        }
        if let Ok(st) = cmd.status() {
            if st.success() {
                return Some(bin.to_string());
            }
        }
    }
    None
}

fn scan_status(root: &Path, edition: Edition) -> WorkspaceStatus {
    let mut st = WorkspaceStatus::default();
    let out = root.join("output");
    let data = out.join("data");
    st.data_ready = data.join("menu.bin").is_file() && data.join("phys.img").is_file();

    if st.data_ready {
        let mut summary = "Ready".to_string();
        if let Ok(raw) = std::fs::read_to_string(data.join("build-info.json")) {
            if let Ok(info) = serde_json::from_str::<BuildInfo>(&raw) {
                let reg = info.region.unwrap_or_else(|| "Custom".into());
                let has_gem = match info.gemballa {
                    Some(serde_json::Value::Bool(b)) => b,
                    Some(serde_json::Value::String(ref s)) => !s.is_empty(),
                    Some(serde_json::Value::Object(_)) => true,
                    _ => false,
                };
                summary = if has_gem {
                    format!("{reg} + Gemballa")
                } else {
                    reg
                };
                if let Some(b) = info.built {
                    if !b.is_empty() {
                        summary.push_str(&format!(" ({b})"));
                    }
                }
                if let Some(src) = info.source {
                    st.data_source = src;
                }
            }
        }
        st.data_summary = summary;
    }

    let base = root.join(edition.out_dir());
    let bin = edition.bin_name();

    st.linux_built = base.join("linux").join(bin).is_file();
    st.windows_built = base.join("windows").join(format!("{bin}.exe")).is_file();
    st.macos_built = base
        .join("macos")
        .join(format!("{bin}.app"))
        .join("Contents/MacOS")
        .join(bin)
        .is_file();
    st.switch_built = base
        .join("switch")
        .join(bin)
        .join(format!("{bin}.nro"))
        .is_file();
    let and_dir = base.join("android");
    st.android_built = and_dir.join(format!("{bin}.apk")).is_file()
        || and_dir.join(format!("{bin}-noembed.apk")).is_file();
    st.ps3_built = base.join("ps3").join(format!("{bin}.iso")).is_file();
    st.psp_built = base.join("psp").join(format!("{bin}.iso")).is_file();
    st.has_custom_icon = out.join("switch/custom_icon.jpg").is_file();
    st
}

fn validate_dump_dir(p: &str) -> Option<&'static str> {
    let trimmed = p.trim();
    if trimmed.is_empty() {
        return None;
    }
    let path = Path::new(trimmed);
    if !path.is_dir() {
        return Some("Folder not found");
    }
    if path.join("main").is_file() && path.join("data").is_dir() {
        Some("Valid dump")
    } else if path.join("main").is_file() {
        Some("Missing data/")
    } else {
        Some("Missing main")
    }
}

fn parse_step_marker(line: &str) -> Option<(usize, usize, String)> {
    let rest = line.strip_prefix("[FURA_STEP ")?;
    let end = rest.find(']')?;
    let frac = &rest[..end];
    let msg = rest[end + 1..].trim().to_string();
    let mut it = frac.split('/');
    let cur = it.next()?.parse::<usize>().ok()?;
    let total = it.next()?.parse::<usize>().ok()?;
    Some((cur, total.max(1), msg))
}

fn open_folder(path: &Path) {
    let _ = std::fs::create_dir_all(path);
    #[cfg(target_os = "windows")]
    let _ = Command::new("explorer").arg(path).spawn();
    #[cfg(target_os = "macos")]
    let _ = Command::new("open").arg(path).spawn();
    #[cfg(all(unix, not(target_os = "macos")))]
    let _ = Command::new("xdg-open").arg(path).spawn();
}

impl SetupApp {
    fn new(cc: &eframe::CreationContext<'_>) -> Self {
        apply_arcade_theme(&cc.egui_ctx);

        let repo_root = find_repo_root();
        let python_bin = repo_root.as_deref().and_then(find_python);
        let edition = Edition::Full;
        let status = repo_root
            .as_deref()
            .map(|r| scan_status(r, edition))
            .unwrap_or_default();

        let arcade_dump = status.data_source.clone();
        let data_expanded = !status.data_ready;
        let switch_custom_icon = status.has_custom_icon;

        Self {
            repo_root,
            python_bin,
            edition,
            status,
            data_expanded,
            arcade_dump,
            gemballa_dump: String::new(),
            skip_media: false,
            force_full: false,
            plat_linux: cfg!(target_os = "linux"),
            plat_windows: cfg!(target_os = "windows"),
            plat_macos: cfg!(target_os = "macos"),
            plat_switch: false,
            plat_android: false,
            plat_ps3: false,
            plat_psp: false,
            switch_custom_icon,
            switch_icon_path: String::new(),
            android_embed: true,
            android_vulkan: true,
            mini_scenery: "none",
            mini_half_cars: true,
            mini_no_movies: true,
            mini_soft_roads: true,
            mini_no_night: true,
            mini_few_ghosts: true,
            mini_kbps: 64,
            running: false,
            step_cur: 0,
            step_total: 1,
            step_msg: String::new(),
            last_result: None,
            rx: None,
            active_child: Arc::new(Mutex::new(None)),
            log_expanded: false,
            logs: Vec::new(),
            auto_scroll: true,
        }
    }

    fn refresh_status(&mut self) {
        if let Some(root) = &self.repo_root {
            self.status = scan_status(root, self.edition);
            if self.arcade_dump.is_empty() && !self.status.data_source.is_empty() {
                self.arcade_dump = self.status.data_source.clone();
            }
        }
    }

    /// the PSP port is Micro only; it has no memory for city buildings
    fn builds_psp(&self) -> bool {
        cfg!(target_os = "linux") && self.edition == Edition::Micro && self.plat_psp
    }

    fn selected_platforms(&self) -> Vec<&'static str> {
        let mut v = Vec::new();
        if self.edition.small() {
            if self.plat_android {
                v.push("android");
            }
            if cfg!(target_os = "linux") && self.plat_ps3 {
                v.push("ps3");
            }
            if self.builds_psp() {
                v.push("psp");
            }
            return v;
        }
        if cfg!(target_os = "linux") && self.plat_linux {
            v.push("linux");
        }
        if (cfg!(target_os = "linux") || cfg!(target_os = "windows")) && self.plat_windows {
            v.push("windows");
        }
        if cfg!(target_os = "macos") && self.plat_macos {
            v.push("macos");
        }
        if self.plat_switch {
            v.push("switch");
        }
        if self.plat_android {
            v.push("android");
        }
        v
    }

    fn start_task(&mut self, mode: &str, ctx: egui::Context) {
        if self.running {
            return;
        }
        let Some(root) = self.repo_root.clone() else {
            self.last_result = Some((false, "Could not locate setup.py / build.py repo root.".into()));
            return;
        };
        let Some(py) = self.python_bin.clone() else {
            self.last_result = Some((false, "Python 3.9+ not found in PATH.".into()));
            return;
        };

        let plats = self.selected_platforms();
        if (mode == "build" || mode == "both") && plats.is_empty() {
            self.last_result = Some((false, "Select at least one target platform first.".into()));
            return;
        }
        if (mode == "data" || mode == "both") && self.arcade_dump.trim().is_empty() {
            self.data_expanded = true;
            self.last_result = Some((false, "Choose your WMMT 3DX+ arcade dump folder first.".into()));
            return;
        }

        let mut args: Vec<String> = vec![
            root.join("setup.py").to_string_lossy().into_owned(),
            "--mode".into(),
            mode.into(),
            "--edition".into(),
            self.edition.flag().into(),
            "-y".into(),
        ];

        if mode == "data" || mode == "both" {
            args.push(self.arcade_dump.trim().to_string());
            if !self.gemballa_dump.trim().is_empty() {
                args.push("--gemballa".into());
                args.push(self.gemballa_dump.trim().to_string());
            } else {
                args.push("--gemballa".into());
                args.push("none".into());
            }
            if self.skip_media {
                args.push("--no-media".into());
            }
            if self.force_full {
                args.push("--full".into());
            }
        }

        if mode == "build" || mode == "both" || mode == "tools" {
            let p_arg = if plats.is_empty() {
                "host".to_string()
            } else {
                plats.join(",")
            };
            args.push("--platforms".into());
            args.push(p_arg);
        }

        if (mode == "build" || mode == "both") && self.edition.small() {
            args.extend(["--scenery".into(), if self.builds_psp() { "none" } else { self.mini_scenery }.into()]);
            args.extend(["--cars".into(), if self.mini_half_cars { "half" } else { "full" }.into()]);
            args.extend(["--bgm-kbps".into(), self.mini_kbps.to_string()]);
            args.extend(["--roads".into(), if self.mini_soft_roads { "half" } else { "full" }.into()]);
            args.extend(["--ghosts".into(), if self.mini_few_ghosts { "20" } else { "0" }.into()]);
            args.push(if self.mini_no_movies { "--no-movies" } else { "--movies" }.into());
            args.push(if self.mini_no_night { "--no-night" } else { "--night" }.into());
        }

        if (mode == "build" || mode == "both") && plats.contains(&"switch") {
            if !self.switch_custom_icon {
                args.push("--icon".into());
                args.push("default".into());
            } else if !self.switch_icon_path.trim().is_empty() {
                args.push("--icon".into());
                args.push(self.switch_icon_path.trim().to_string());
            }
        }

        if (mode == "build" || mode == "both") && plats.contains(&"android") {
            if self.android_embed {
                args.push("--embed".into());
            } else {
                args.push("--no-embed".into());
            }
            if !self.android_vulkan {
                args.push("--novk".into());
            }
        }

        self.logs.clear();
        self.logs.push(format!("$ {} {}", py, args.join(" ")));
        self.running = true;
        self.step_cur = 0;
        self.step_total = 1;
        self.step_msg = format!("Starting {mode} ({})...", self.edition.label());
        self.last_result = None;
        self.auto_scroll = true;

        let (tx, rx) = mpsc::channel();
        self.rx = Some(rx);
        let child_slot = Arc::clone(&self.active_child);

        thread::spawn(move || {
            let mut cmd = Command::new(&py);
            cmd.args(&args)
                .current_dir(&root)
                .env("FURA_GUI", "1")
                .env("PYTHONUNBUFFERED", "1")
                .stdout(Stdio::piped())
                .stderr(Stdio::piped());
            #[cfg(windows)]
            {
                use std::os::windows::process::CommandExt;
                cmd.creation_flags(0x08000000);
            }

            let mut child = match cmd.spawn() {
                Ok(c) => c,
                Err(e) => {
                    let _ = tx.send(WorkerEvent::Log(format!("[ERROR] Failed to start Python: {e}")));
                    let _ = tx.send(WorkerEvent::Done(1));
                    ctx.request_repaint();
                    return;
                }
            };

            let stdout = child.stdout.take();
            let stderr = child.stderr.take();
            if let Ok(mut guard) = child_slot.lock() {
                *guard = Some(child);
            }

            let tx_err = tx.clone();
            let ctx_err = ctx.clone();
            let err_handle = stderr.map(|se| {
                thread::spawn(move || {
                    for line in BufReader::new(se).lines().map_while(Result::ok) {
                        let _ = tx_err.send(WorkerEvent::Log(line));
                        ctx_err.request_repaint();
                    }
                })
            });

            if let Some(so) = stdout {
                for line in BufReader::new(so).lines().map_while(Result::ok) {
                    if let Some((cur, total, msg)) = parse_step_marker(&line) {
                        let _ = tx.send(WorkerEvent::Step { cur, total, msg });
                    } else {
                        let _ = tx.send(WorkerEvent::Log(line));
                    }
                    ctx.request_repaint();
                }
            }
            if let Some(h) = err_handle {
                let _ = h.join();
            }

            let code = if let Ok(mut guard) = child_slot.lock() {
                if let Some(mut c) = guard.take() {
                    c.wait().ok().and_then(|s| s.code()).unwrap_or(1)
                } else {
                    130
                }
            } else {
                1
            };
            let _ = tx.send(WorkerEvent::Done(code));
            ctx.request_repaint();
        });
    }

    fn cancel_task(&mut self) {
        if let Ok(mut guard) = self.active_child.lock() {
            if let Some(c) = guard.as_mut() {
                let _ = c.kill();
                self.logs.push("[CANCELLED] Task stopped by user.".into());
            }
        }
    }

    fn poll_worker(&mut self) {
        let mut finished: Option<i32> = None;
        if let Some(rx) = &self.rx {
            while let Ok(ev) = rx.try_recv() {
                match ev {
                    WorkerEvent::Log(line) => {
                        self.logs.push(line);
                        if self.logs.len() > 2500 {
                            self.logs.drain(0..500);
                        }
                    }
                    WorkerEvent::Step { cur, total, msg } => {
                        self.step_cur = cur;
                        self.step_total = total;
                        self.step_msg = msg;
                    }
                    WorkerEvent::Done(code) => {
                        finished = Some(code);
                    }
                }
            }
        }
        if let Some(code) = finished {
            self.running = false;
            self.rx = None;
            self.refresh_status();
            if code == 0 {
                self.step_cur = self.step_total;
                self.step_msg = "Done!".into();
                self.last_result = Some((true, format!("Finished successfully ({} edition).", self.edition.label())));
                if self.status.data_ready {
                    self.data_expanded = false;
                }
            } else {
                self.log_expanded = true;
                self.last_result = Some((false, format!("Stopped with exit code {code}. See log below.")));
            }
        }
    }

    fn handle_dropped_files(&mut self, ctx: &egui::Context) {
        let dropped: Vec<PathBuf> = ctx.input(|i| {
            i.raw
                .dropped_files
                .iter()
                .filter_map(|f| f.path.clone())
                .collect()
        });
        for p in dropped {
            if p.is_dir() {
                let s = p.to_string_lossy().into_owned();
                if self.arcade_dump.trim().is_empty() || !self.status.data_ready {
                    self.arcade_dump = s;
                } else {
                    self.gemballa_dump = s;
                }
                self.data_expanded = true;
            } else if let Some(ext) = p.extension().and_then(|e| e.to_str()) {
                if matches!(ext.to_ascii_lowercase().as_str(), "png" | "jpg" | "jpeg" | "webp") {
                    self.switch_custom_icon = true;
                    self.switch_icon_path = p.to_string_lossy().into_owned();
                    self.plat_switch = true;
                }
            }
        }
    }
}

fn apply_arcade_theme(ctx: &egui::Context) {
    let mut visuals = egui::Visuals::dark();
    visuals.panel_fill = BG_ROOT;
    visuals.window_fill = BG_ROOT;
    visuals.extreme_bg_color = BG_INPUT;
    visuals.widgets.noninteractive.bg_fill = BG_CARD;
    visuals.widgets.noninteractive.fg_stroke = Stroke::new(1.0_f32, TEXT_MAIN);
    visuals.widgets.noninteractive.bg_stroke = Stroke::new(1.0_f32, BORDER);
    visuals.widgets.inactive.bg_fill = Color32::from_rgb(0x23, 0x2A, 0x38);
    visuals.widgets.inactive.fg_stroke = Stroke::new(1.0_f32, TEXT_MAIN);
    visuals.widgets.inactive.bg_stroke = Stroke::new(1.0_f32, BORDER);
    visuals.widgets.hovered.bg_fill = Color32::from_rgb(0x2E, 0x37, 0x49);
    visuals.widgets.hovered.bg_stroke = Stroke::new(1.0_f32, ACCENT);
    visuals.widgets.active.bg_fill = Color32::from_rgb(0x37, 0x41, 0x56);
    visuals.selection.bg_fill = Color32::from_rgba_unmultiplied(0xF5, 0x9E, 0x0B, 64);
    visuals.selection.stroke = Stroke::new(1.0_f32, ACCENT);
    ctx.set_visuals(visuals);

    let mut style = (*ctx.style()).clone();
    style.spacing.item_spacing = Vec2::new(8.0, 8.0);
    style.spacing.button_padding = Vec2::new(12.0, 6.0);
    ctx.set_style(style);
}

fn pill(ui: &mut egui::Ui, text: &str, color: Color32) {
    egui::Frame::new()
        .fill(Color32::from_rgba_unmultiplied(color.r(), color.g(), color.b(), 32))
        .stroke(Stroke::new(1.0_f32, color))
        .corner_radius(CornerRadius::same(12))
        .inner_margin(Margin::symmetric(10, 3))
        .show(ui, |ui| {
            ui.label(RichText::new(text).color(color).size(12.0).strong());
        });
}

fn card_frame() -> egui::Frame {
    egui::Frame::new()
        .fill(BG_CARD)
        .stroke(Stroke::new(1.0_f32, BORDER))
        .corner_radius(CornerRadius::same(10))
        .inner_margin(Margin::same(14))
}

impl eframe::App for SetupApp {
    fn update(&mut self, ctx: &egui::Context, _frame: &mut eframe::Frame) {
        self.poll_worker();
        self.handle_dropped_files(ctx);

        if self.running {
            ctx.request_repaint_after(std::time::Duration::from_millis(80));
        }

        // Top header panel
        egui::TopBottomPanel::top("header")
            .frame(
                egui::Frame::new()
                    .fill(Color32::from_rgb(0x16, 0x1A, 0x24))
                    .stroke(Stroke::new(1.0_f32, BORDER))
                    .inner_margin(Margin::symmetric(18, 12)),
            )
            .show(ctx, |ui| {
                ui.horizontal(|ui| {
                    // Brand badge
                    egui::Frame::new()
                        .fill(ACCENT)
                        .corner_radius(CornerRadius::same(6))
                        .inner_margin(Margin::symmetric(8, 4))
                        .show(ui, |ui| {
                            ui.label(RichText::new("FDX").color(Color32::BLACK).strong().size(14.0));
                        });
                    ui.add_space(4.0);
                    ui.label(RichText::new("FURA3DXPLUS SETUP").color(TEXT_MAIN).strong().size(18.0));
                    ui.label(RichText::new(APP_VERSION).color(TEXT_MUTED).size(13.0));

                    ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                        if ui
                            .add_enabled(!self.running, egui::Button::new("Refresh"))
                            .clicked()
                        {
                            self.refresh_status();
                        }
                        if self.python_bin.is_some() {
                            pill(ui, "PYTHON: OK", GREEN);
                        } else {
                            pill(ui, "PYTHON: MISSING", RED);
                        }
                        if self.status.data_ready {
                            pill(ui, "DATA: READY", GREEN);
                        } else {
                            pill(ui, "DATA: NEEDED", ACCENT);
                        }
                    });
                });

                ui.add_space(8.0);
                ui.horizontal(|ui| {
                    ui.label(RichText::new("Edition:").color(TEXT_MUTED).strong());
                    let prev = self.edition;
                    ui.add_enabled_ui(!self.running, |ui| {
                        let full_sel = self.edition == Edition::Full;
                        if ui
                            .selectable_label(
                                full_sel,
                                RichText::new("  FULL  (all features)  ")
                                    .strong()
                                    .color(if full_sel { ACCENT } else { TEXT_MAIN }),
                            )
                            .clicked()
                        {
                            self.edition = Edition::Full;
                        }
                        let lite_sel = self.edition == Edition::Lite;
                        if ui
                            .selectable_label(
                                lite_sel,
                                RichText::new("  LITE  (vanilla + fixes)  ")
                                    .strong()
                                    .color(if lite_sel { CYAN } else { TEXT_MAIN }),
                            )
                            .clicked()
                        {
                            self.edition = Edition::Lite;
                        }
                        for (ed, text, tip) in [
                            (Edition::Mini, "  MINI  ", "Android, PS3: Full with a smaller copy of the data, for old phones and TV boxes"),
                            (Edition::Micro, "  MICRO  ", "Android, PS3, PSP: Lite with a smaller copy of the data"),
                        ] {
                            let sel = self.edition == ed;
                            let label = RichText::new(text).strong().color(if sel { GREEN } else { TEXT_MAIN });
                            if ui.selectable_label(sel, label).on_hover_text(tip).clicked() {
                                self.edition = ed;
                            }
                        }
                    });
                    if self.edition != prev {
                        if self.edition.small() && self.selected_platforms().is_empty() {
                            self.plat_android = true;
                        }
                        self.refresh_status();
                    }
                });
            });

        egui::CentralPanel::default()
            .frame(egui::Frame::new().fill(BG_ROOT).inner_margin(Margin::same(16)))
            .show(ctx, |ui| {
                if self.repo_root.is_none() {
                    card_frame().show(ui, |ui| {
                        ui.label(
                            RichText::new("Could not find Fura3DXPlus repository (setup.py & build.py).")
                                .color(RED)
                                .strong(),
                        );
                        ui.label(
                            RichText::new("Place Fura3DXPlus-Setup inside your Fura3DXPlus folder and relaunch.")
                                .color(TEXT_MUTED),
                        );
                    });
                    return;
                }

                egui::ScrollArea::vertical().show(ui, |ui| {
                    // ── CARD 1: GAME DATA ──────────────────────────────────────────────
                    card_frame().show(ui, |ui| {
                        ui.horizontal(|ui| {
                            ui.label(
                                RichText::new("1. GAME DATA (Shared across Full & Lite)")
                                    .color(TEXT_MAIN)
                                    .strong()
                                    .size(14.0),
                            );
                            ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                                let toggle_txt = if self.data_expanded { "Hide" } else { "Change / Reconvert" };
                                if ui.button(toggle_txt).clicked() {
                                    self.data_expanded = !self.data_expanded;
                                }
                                if self.status.data_ready {
                                    pill(ui, &format!("OK: {}", self.status.data_summary), GREEN);
                                } else {
                                    pill(ui, "Required once", ACCENT);
                                }
                            });
                        });

                        if self.data_expanded {
                            ui.add_space(8.0);
                            ui.label(
                                RichText::new("Select or drag-and-drop your legal WMMT 3DX+ arcade dump folder (containing `main` and `data/`).")
                                    .color(TEXT_MUTED)
                                    .size(12.0),
                            );
                            ui.add_space(6.0);

                            egui::Grid::new("data_grid")
                                .num_columns(3)
                                .spacing([8.0, 8.0])
                                .show(ui, |ui| {
                                    ui.label(RichText::new("Arcade Dump:").color(TEXT_MAIN));
                                    ui.add_enabled(
                                        !self.running,
                                        egui::TextEdit::singleline(&mut self.arcade_dump)
                                            .desired_width(470.0)
                                            .hint_text("Path to WMMT 3DX+ dump (Export or Japan)"),
                                    );
                                    ui.horizontal(|ui| {
                                        if ui.add_enabled(!self.running, egui::Button::new("Browse...")).clicked() {
                                            if let Some(p) = rfd::FileDialog::new().set_title("Select WMMT 3DX+ Dump Folder").pick_folder() {
                                                self.arcade_dump = p.to_string_lossy().into_owned();
                                            }
                                        }
                                        if let Some(v) = validate_dump_dir(&self.arcade_dump) {
                                            let col = if v == "Valid dump" { GREEN } else { RED };
                                            ui.label(RichText::new(v).color(col).size(12.0));
                                        }
                                    });
                                    ui.end_row();

                                    ui.label(RichText::new("Gemballa (JP):").color(TEXT_MUTED));
                                    ui.add_enabled(
                                        !self.running,
                                        egui::TextEdit::singleline(&mut self.gemballa_dump)
                                            .desired_width(470.0)
                                            .hint_text("Optional Japan dump folder for Gemballa cars (leave blank to skip)"),
                                    );
                                    ui.horizontal(|ui| {
                                        if ui.add_enabled(!self.running, egui::Button::new("Browse...")).clicked() {
                                            if let Some(p) = rfd::FileDialog::new().set_title("Select Japan Dump Folder (Gemballa)").pick_folder() {
                                                self.gemballa_dump = p.to_string_lossy().into_owned();
                                            }
                                        }
                                        if !self.gemballa_dump.is_empty()
                                            && ui.add_enabled(!self.running, egui::Button::new("Clear")).clicked()
                                        {
                                            self.gemballa_dump.clear();
                                        }
                                    });
                                    ui.end_row();
                                });

                            ui.add_space(6.0);
                            ui.add_enabled_ui(!self.running, |ui| {
                                ui.horizontal(|ui| {
                                    ui.checkbox(&mut self.skip_media, "Skip Movies & Audio (Fast)");
                                    ui.add_space(16.0);
                                    ui.checkbox(&mut self.force_full, "Force Full Reconversion");
                                });
                            });
                        }
                    });

                    ui.add_space(10.0);

                    // ── CARD 2: TARGET PLATFORMS ───────────────────────────────────────
                    card_frame().show(ui, |ui| {
                        ui.horizontal(|ui| {
                            let dest_hint = format!("{}/", self.edition.out_dir());
                            ui.label(
                                RichText::new(format!("2. TARGET PLATFORMS (Stages to {dest_hint}, reuses shared data)"))
                                    .color(TEXT_MAIN)
                                    .strong()
                                    .size(14.0),
                            );
                            ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                                ui.add_enabled_ui(!self.running, |ui| {
                                    if ui.small_button("None").clicked() {
                                        self.plat_linux = false;
                                        self.plat_windows = false;
                                        self.plat_macos = false;
                                        self.plat_switch = false;
                                        self.plat_android = false;
                                        self.plat_ps3 = false;
                                        self.plat_psp = false;
                                    }
                                    if ui.small_button("All").clicked() {
                                        self.plat_linux = cfg!(target_os = "linux");
                                        self.plat_windows = cfg!(target_os = "linux") || cfg!(target_os = "windows");
                                        self.plat_macos = cfg!(target_os = "macos");
                                        self.plat_switch = true;
                                        self.plat_android = true;
                                        self.plat_ps3 = true;
                                        self.plat_psp = true;
                                    }
                                    if !self.edition.small() && ui.small_button("This OS").clicked() {
                                        self.plat_linux = cfg!(target_os = "linux");
                                        self.plat_windows = cfg!(target_os = "windows");
                                        self.plat_macos = cfg!(target_os = "macos");
                                        self.plat_switch = false;
                                        self.plat_android = false;
                                    }
                                });
                            });
                        });

                        ui.add_space(8.0);
                        ui.add_enabled_ui(!self.running, |ui| {
                            if self.edition.small() {
                                ui.horizontal(|ui| {
                                    ui.checkbox(&mut self.plat_android, RichText::new("Android (arm64-v8a APK)").strong());
                                    if self.status.android_built {
                                        pill(ui, "Built", GREEN);
                                    }
                                    ui.add_space(16.0);
                                    if cfg!(target_os = "linux") {
                                        ui.checkbox(&mut self.plat_ps3, RichText::new("PlayStation 3 (ISO)").strong())
                                            .on_hover_text("Experimental. Custom firmware or HEN, or RPCS3. Needs ps3dev: docs/platforms/PS3_PSP.md");
                                        if self.status.ps3_built {
                                            pill(ui, "Built", GREEN);
                                        }
                                        ui.add_space(16.0);
                                        if self.edition == Edition::Micro {
                                            ui.checkbox(&mut self.plat_psp, RichText::new("PSP (ISO)").strong())
                                                .on_hover_text("Experimental. PSP-2000 or later with custom firmware, or PPSSPP. Needs pspdev: docs/platforms/PS3_PSP.md");
                                            if self.status.psp_built {
                                                pill(ui, "Built", GREEN);
                                            }
                                        } else {
                                            ui.label(RichText::new("PSP: Micro only").color(TEXT_MUTED).size(12.0));
                                        }
                                    } else {
                                        ui.label(RichText::new("PS3 / PSP build on Linux only").color(TEXT_MUTED).size(12.0));
                                    }
                                });
                                ui.label(RichText::new("The data copy is made from output/data (no reconversion).").color(TEXT_MUTED).size(12.0));
                                ui.horizontal(|ui| {
                                    ui.label(RichText::new("City scenery:").color(CYAN).strong());
                                    if self.builds_psp() {
                                        ui.label("No buildings (the PSP has no memory for them)");
                                    } else {
                                        ui.radio_value(&mut self.mini_scenery, "full", "Full size");
                                        ui.radio_value(&mut self.mini_scenery, "half", "Half size");
                                        ui.radio_value(&mut self.mini_scenery, "none", "No buildings");
                                    }
                                });
                                ui.horizontal(|ui| {
                                    ui.label(RichText::new("Music:").color(CYAN).strong());
                                    ui.radio_value(&mut self.mini_kbps, 0, "As it is");
                                    ui.radio_value(&mut self.mini_kbps, 96, "96 kbps");
                                    ui.radio_value(&mut self.mini_kbps, 64, "64 kbps");
                                    ui.add_space(16.0);
                                    ui.checkbox(&mut self.mini_half_cars, "Half-size car textures");
                                });
                                ui.horizontal(|ui| {
                                    ui.checkbox(&mut self.mini_soft_roads, "Half-size road and wall textures");
                                    ui.checkbox(&mut self.mini_no_movies, "No videos");
                                    ui.checkbox(&mut self.mini_no_night, "No night cities");
                                    ui.checkbox(&mut self.mini_few_ghosts, "Fewer Ghost Battle rivals");
                                });
                            } else {
                            egui::Grid::new("plat_grid")
                                .num_columns(2)
                                .min_col_width(380.0)
                                .spacing([18.0, 8.0])
                                .show(ui, |ui| {
                                    if cfg!(target_os = "linux") {
                                        ui.horizontal(|ui| {
                                            ui.checkbox(&mut self.plat_linux, RichText::new("Linux (x86_64)").strong());
                                            if self.status.linux_built {
                                                pill(ui, "Built", GREEN);
                                            }
                                        });
                                        ui.horizontal(|ui| {
                                            ui.checkbox(&mut self.plat_windows, RichText::new("Windows (x86_64 cross-compile)").strong());
                                            if self.status.windows_built {
                                                pill(ui, "Built", GREEN);
                                            }
                                        });
                                        ui.end_row();
                                    } else if cfg!(target_os = "windows") {
                                        ui.horizontal(|ui| {
                                            ui.checkbox(&mut self.plat_windows, RichText::new("Windows (x86_64)").strong());
                                            if self.status.windows_built {
                                                pill(ui, "Built", GREEN);
                                            }
                                        });
                                        ui.label(RichText::new("Linux / macOS require their native OS").color(TEXT_MUTED).size(12.0));
                                        ui.end_row();
                                    } else {
                                        ui.horizontal(|ui| {
                                            ui.checkbox(&mut self.plat_macos, RichText::new("macOS (.app)").strong());
                                            if self.status.macos_built {
                                                pill(ui, "Built", GREEN);
                                            }
                                        });
                                        ui.label(RichText::new("Windows / Linux require their native OS").color(TEXT_MUTED).size(12.0));
                                        ui.end_row();
                                    }

                                    ui.horizontal(|ui| {
                                        ui.checkbox(&mut self.plat_switch, RichText::new("Nintendo Switch 1 (deko3d .nro)").strong());
                                        if self.status.switch_built {
                                            pill(ui, "Built", GREEN);
                                        }
                                    });
                                    ui.horizontal(|ui| {
                                        ui.checkbox(&mut self.plat_android, RichText::new("Android (arm64-v8a APK)").strong());
                                        if self.status.android_built {
                                            pill(ui, "Built", GREEN);
                                        }
                                    });
                                    ui.end_row();
                                });
                            }

                            // Context-sensitive Switch options
                            if self.plat_switch && !self.edition.small() {
                                ui.add_space(6.0);
                                ui.separator();
                                ui.horizontal(|ui| {
                                    ui.label(RichText::new("Switch Icon:").color(CYAN).strong());
                                    ui.radio_value(&mut self.switch_custom_icon, false, "Default FDX");
                                    ui.radio_value(&mut self.switch_custom_icon, true, "Custom");
                                    if self.switch_custom_icon {
                                        if ui.button("Pick Image...").clicked() {
                                            if let Some(p) = rfd::FileDialog::new()
                                                .add_filter("Images", &["png", "jpg", "jpeg", "webp"])
                                                .pick_file()
                                            {
                                                self.switch_icon_path = p.to_string_lossy().into_owned();
                                            }
                                        }
                                        let ic_lbl = if !self.switch_icon_path.is_empty() {
                                            Path::new(&self.switch_icon_path)
                                                .file_name()
                                                .map(|s| s.to_string_lossy().into_owned())
                                                .unwrap_or_else(|| self.switch_icon_path.clone())
                                        } else if self.status.has_custom_icon {
                                            "(keeping existing custom_icon.jpg)".into()
                                        } else {
                                            "(drop PNG/JPG or click Pick Image)".into()
                                        };
                                        ui.label(RichText::new(ic_lbl).color(TEXT_MUTED).size(12.0));
                                    }
                                });
                            }

                            // Context-sensitive Android options
                            if self.plat_android {
                                ui.add_space(4.0);
                                ui.separator();
                                ui.horizontal(|ui| {
                                    ui.label(RichText::new("Android APK:").color(CYAN).strong());
                                    ui.radio_value(&mut self.android_embed, true, "One APK with the data");
                                    ui.radio_value(&mut self.android_embed, false, "Small APK + data zip");
                                    ui.add_space(16.0);
                                    ui.label(RichText::new("GPU:").color(CYAN).strong());
                                    ui.radio_value(&mut self.android_vulkan, true, "Vulkan");
                                    ui.radio_value(&mut self.android_vulkan, false, "GLES3");
                                });
                            }
                        });
                    });

                    ui.add_space(12.0);

                    // ── PRIMARY ONE-BUTTON ACTION BAR ──────────────────────────────────
                    let (cta_label, cta_mode) = if self.status.data_ready {
                        (
                            format!("▶   BUILD SELECTED PLATFORMS ({})", self.edition.label()),
                            "build",
                        )
                    } else {
                        (
                            format!("▶   CONVERT DATA & BUILD ({})", self.edition.label()),
                            "both",
                        )
                    };

                    ui.horizontal(|ui| {
                        let cta = egui::Button::new(
                            RichText::new(cta_label)
                                .color(Color32::BLACK)
                                .strong()
                                .size(15.0),
                        )
                        .fill(if self.running { Color32::from_rgb(0x64, 0x74, 0x8B) } else { ACCENT })
                        .corner_radius(CornerRadius::same(8))
                        .min_size(Vec2::new(360.0, 42.0));

                        let resp = ui.add_enabled(!self.running, cta);
                        if resp.hovered() && !self.running {
                            ctx.set_cursor_icon(egui::CursorIcon::PointingHand);
                        }
                        if resp.clicked() {
                            self.start_task(cta_mode, ctx.clone());
                        }

                        ui.add_space(6.0);
                        if ui
                            .add_enabled(!self.running, egui::Button::new("Data Only").min_size(Vec2::new(96.0, 42.0)))
                            .clicked()
                        {
                            self.start_task("data", ctx.clone());
                        }
                        if ui
                            .add_enabled(!self.running, egui::Button::new("Check Tools").min_size(Vec2::new(108.0, 42.0)))
                            .clicked()
                        {
                            self.start_task("tools", ctx.clone());
                        }
                        if ui
                            .add(egui::Button::new("Open output/").min_size(Vec2::new(108.0, 42.0)))
                            .clicked()
                        {
                            if let Some(root) = &self.repo_root {
                                let p = root.join(self.edition.out_dir());
                                open_folder(&p);
                            }
                        }
                    });

                    ui.add_space(10.0);

                    // ── PROGRESS BAR & STATUS BANNER ───────────────────────────────────
                    if self.running || self.last_result.is_some() {
                        card_frame().show(ui, |ui| {
                            if self.running {
                                ui.horizontal(|ui| {
                                    ui.spinner();
                                    ui.label(RichText::new(&self.step_msg).color(ACCENT_HOVER).strong());
                                    ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                                        let cancel = egui::Button::new(RichText::new("Cancel").color(Color32::WHITE).strong())
                                            .fill(RED);
                                        if ui.add(cancel).clicked() {
                                            self.cancel_task();
                                        }
                                    });
                                });
                                ui.add_space(6.0);
                                let frac = if self.step_total > 0 {
                                    (self.step_cur as f32 / self.step_total as f32).clamp(0.05, 1.0)
                                } else {
                                    0.15
                                };
                                ui.add(
                                    egui::ProgressBar::new(frac)
                                        .animate(true)
                                        .show_percentage(),
                                );
                            } else if let Some((ok, msg)) = &self.last_result {
                                let col = if *ok { GREEN } else { RED };
                                ui.label(RichText::new(msg).color(col).strong().size(13.5));
                            }
                        });
                        ui.add_space(8.0);
                    }

                    // ── COLLAPSIBLE LIVE LOG DRAWER ────────────────────────────────────
                    ui.horizontal(|ui| {
                        let arrow = if self.log_expanded { "▼" } else { "▶" };
                        if ui
                            .button(format!("{arrow} Live Build Log ({} lines)", self.logs.len()))
                            .clicked()
                        {
                            self.log_expanded = !self.log_expanded;
                        }
                        if !self.logs.is_empty() {
                            if ui.small_button("Copy Log").clicked() {
                                ctx.copy_text(self.logs.join("\n"));
                            }
                            if ui.small_button("Clear").clicked() {
                                self.logs.clear();
                            }
                        }
                    });

                    if self.log_expanded {
                        ui.add_space(4.0);
                        egui::Frame::new()
                            .fill(BG_LOG)
                            .stroke(Stroke::new(1.0_f32, BORDER))
                            .corner_radius(CornerRadius::same(8))
                            .inner_margin(Margin::same(10))
                            .show(ui, |ui| {
                                egui::ScrollArea::vertical()
                                    .max_height(190.0)
                                    .stick_to_bottom(self.auto_scroll)
                                    .show(ui, |ui| {
                                        ui.set_min_width(ui.available_width());
                                        for line in &self.logs {
                                            let col = if line.contains("ERROR")
                                                || line.contains("error:")
                                                || line.contains("FAILED")
                                                || line.contains("Traceback")
                                            {
                                                RED
                                            } else if line.starts_with(">>>")
                                                || line.starts_with("<<<")
                                                || line.starts_with("staged ")
                                                || line.starts_with("built ")
                                            {
                                                GREEN
                                            } else if line.starts_with("$ ") || line.starts_with("---") {
                                                CYAN
                                            } else {
                                                TEXT_MUTED
                                            };
                                            ui.label(RichText::new(line).monospace().size(11.5).color(col));
                                        }
                                    });
                            });
                    }
                });
            });
    }
}

fn main() -> eframe::Result<()> {
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_inner_size([880.0, 620.0])
            .with_min_inner_size([740.0, 500.0])
            .with_drag_and_drop(true)
            .with_title("Fura3DXPlus Setup"),
        ..Default::default()
    };
    eframe::run_native(
        "Fura3DXPlus Setup",
        options,
        Box::new(|cc| Ok(Box::new(SetupApp::new(cc)))),
    )
}
