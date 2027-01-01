#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]
//! The Setup app: a window over setup.py. worker.rs runs it, choice.rs decides what it is asked to do, pages.rs and theme.rs draw.
mod choice;
mod pages;
mod theme;
mod worker;

use choice::{Choice, Icon};
use eframe::egui;
use std::path::{Path, PathBuf};
use std::sync::mpsc::{channel, Receiver, Sender};
use std::time::Instant;
use worker::{Event, Job, Release, Status};

#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Page {
    Game,
    Build,
    Tools,
    Log,
}

/// setup.py at work
struct Run {
    job: Job,
    rx: Receiver<Event>,
    mode: String,
    targets: Vec<String>,
    edition: &'static str,
    step: (usize, usize, String),
    bar: Option<(f32, i64, String)>,
    since: Instant,
    stopping: bool,
}

impl Run {
    /// which of the targets is being built: they are the last steps of a run
    fn building(&self) -> Option<usize> {
        (self.step.0 + self.targets.len()).checked_sub(self.step.1 + 1).filter(|i| *i < self.targets.len())
    }
}

/// how the last run ended
enum Ended {
    /// what was built (nothing: only data or tools), in which edition
    Good { mode: String, targets: Vec<String>, edition: &'static str },
    Bad { text: String, log: String },
}

struct App {
    root: Option<PathBuf>,
    python: Option<String>,
    version: String,
    st: Status,
    /// the number of the newest question to setup.py --mode status, and whether its answer came
    asked: u64,
    answered: u64,
    tx: Sender<(u64, Result<Status, String>)>,
    rx: Receiver<(u64, Result<Status, String>)>,
    /// a newer release, once GitHub has answered and until it is put away
    news: Option<Release>,
    news_rx: Receiver<Release>,
    page: Page,
    c: Choice,
    earlier: String,
    advanced: bool,
    smaller: bool,
    run: Option<Run>,
    ended: Option<Ended>,
    fail: Option<(String, String)>,
    log: Vec<String>,
    closing: bool,
}

impl App {
    fn new(cc: &eframe::CreationContext<'_>) -> Self {
        theme::setup(&cc.egui_ctx);
        let root = worker::find_repo_root();
        let python = root.as_deref().and_then(worker::find_python);
        let version = root.as_deref().map(worker::version).unwrap_or_default();
        let (tx, rx) = channel();
        let (news_tx, news_rx) = channel();
        if let (Some(r), Some(p)) = (&root, &python) {
            worker::ask_release(p.clone(), r.clone(), news_tx, cc.egui_ctx.clone());
        }
        let mut a = App {
            root, python, version, st: Status::default(), asked: 0, answered: 0, tx, rx, news: None, news_rx, page: Page::Game, c: Choice::default(), earlier: String::new(), advanced: false,
            smaller: false, run: None, ended: None, fail: None, log: Vec::new(), closing: false,
        };
        a.ask(&cc.egui_ctx);
        a
    }

    fn known(&self) -> bool {
        self.answered > 0
    }

    /// asks setup.py what is here; the folders in the fields count once the first answer has filled them
    fn ask(&mut self, ctx: &egui::Context) {
        let (Some(root), Some(py)) = (self.root.clone(), self.python.clone()) else { return };
        let mut args: Vec<String> = vec!["--mode".into(), "status".into()];
        if self.known() {
            args.extend(["--gemballa".into(), if self.c.japan.is_empty() { "none".into() } else { self.c.japan.clone() }]);
        }
        if !self.earlier.is_empty() {
            args.extend(["--earlier".into(), self.earlier.clone()]);
        }
        if self.known() && !self.c.dump.is_empty() {
            args.extend(["--".into(), self.c.dump.clone()]);
        }
        self.asked += 1;
        worker::ask_status(py, root, args, self.asked, self.tx.clone(), ctx.clone());
    }

    fn take_status(&mut self) {
        while let Ok((n, r)) = self.rx.try_recv() {
            if n < self.asked {
                continue; // (an answer to an older question)
            }
            match r {
                Ok(st) => {
                    if !self.known() {
                        self.page = if st.data.ready { Page::Build } else { Page::Game };
                    }
                    self.c.dump = st.dump.path.clone();
                    self.c.japan = st.japan.path.clone();
                    if !self.known() || st.data.built != self.st.data.built || st.data.adopted != self.st.data.adopted {
                        self.c.keep = st.data.adopted || st.data.kept;
                    }
                    self.st = st;
                }
                Err(e) => self.ended = Some(Ended::Bad { text: format!("The setup could not look at this folder.\n{}", tail(&e, 6)), log: String::new() }),
            }
            self.answered = n;
        }
    }

    fn start(&mut self, mode: &str, args: Vec<String>, ctx: &egui::Context) {
        let (Some(root), Some(py), None) = (&self.root, &self.python, &self.run) else { return };
        self.log = vec![format!("setup.py {}", args.join(" "))];
        self.ended = None;
        self.fail = None;
        let (tx, rx) = channel();
        match worker::start(py, root, &args, tx, ctx.clone()) {
            Ok(job) => {
                let targets = if matches!(mode, "build" | "both") { self.c.targets(&self.st) } else { Vec::new() };
                self.run = Some(Run { job, rx, mode: mode.into(), targets, edition: self.c.edition, step: (0, 1, "Starting".into()), bar: None, since: Instant::now(), stopping: false });
            }
            Err(text) => self.ended = Some(Ended::Bad { text, log: String::new() }),
        }
    }

    /// starts what the choices ask for
    fn go(&mut self, mode: &str, ctx: &egui::Context) {
        let args = self.c.args(mode, &self.st);
        self.start(mode, args, ctx);
    }

    fn adopt(&mut self, ctx: &egui::Context) {
        let path = self.st.earlier.path.clone();
        self.start("adopt", ["--mode", "adopt", "--", &path].map(String::from).to_vec(), ctx);
    }

    fn take_events(&mut self, ctx: &egui::Context) {
        let Some(run) = &mut self.run else { return };
        let mut code = None;
        while let Ok(e) = run.rx.try_recv() {
            match e {
                Event::Log(l) => {
                    self.log.push(l);
                    if self.log.len() > 6000 {
                        self.log.drain(..1000);
                    }
                }
                Event::Step { cur, total, msg } => {
                    self.log.push(format!("--- {msg}"));
                    run.step = (cur, total, msg);
                    run.bar = None;
                }
                Event::Bar { frac, left, label } => run.bar = Some((frac, left, label)),
                Event::Fail { text, log } => self.fail = Some((text, log)),
                Event::Done(c) => code = Some(c),
            }
        }
        let Some(code) = code else {
            ctx.request_repaint_after(std::time::Duration::from_millis(500)); // (the clock)
            return;
        };
        let run = self.run.take().unwrap();
        if run.mode == "update" && code == 0 {
            self.news = None;
            if worker::restart(self.root.as_ref().unwrap()) {
                return ctx.send_viewport_cmd(egui::ViewportCommand::Close);
            }
        }
        if run.mode == "adopt" && code == 0 {
            self.earlier.clear();
            self.c = Choice { platforms: self.c.platforms.clone(), edition: self.c.edition, ..Choice::default() };
            self.answered = 0; // (the folders the earlier build remembers count now)
        }
        self.ended = if run.stopping {
            Some(Ended::Bad { text: "Stopped. Nothing is broken: start it again whenever you like.".into(), log: String::new() })
        } else if code == 0 {
            self.c.convert_all = false;
            Some(Ended::Good { mode: run.mode, targets: run.targets, edition: run.edition })
        } else {
            let (text, log) = self.fail.take().unwrap_or_default();
            let text = if text.is_empty() { format!("{} did not work. The last lines were:\n{}", run.step.2.trim_end_matches('.'), tail(&self.log.join("\n"), 6)) } else { text };
            Some(Ended::Bad { text, log })
        };
        if self.closing {
            ctx.send_viewport_cmd(egui::ViewportCommand::Close);
        }
        self.ask(ctx);
    }

    fn stop(&mut self) {
        if let Some(r) = &mut self.run {
            if !r.stopping {
                r.stopping = true;
                r.job.stop();
            }
        }
    }

    /// a folder, a data zip or a picture dropped on the window
    fn take_dropped(&mut self, ctx: &egui::Context) {
        let files: Vec<PathBuf> = ctx.input(|i| i.raw.dropped_files.iter().filter_map(|f| f.path.clone()).collect());
        if self.run.is_some() {
            return;
        }
        // (the first folder is the game, the next one its other version: both may be dropped at once)
        let mut game = matches!(self.st.dump.version.as_str(), "Export" | "Japan") && self.st.dump.problem.is_empty();
        for f in files {
            let s = f.to_string_lossy().into_owned();
            let ext = f.extension().and_then(|e| e.to_str()).unwrap_or("").to_ascii_lowercase();
            if matches!(ext.as_str(), "png" | "jpg" | "jpeg" | "webp") {
                self.c.icon = Icon::Picture(s);
                self.page = Page::Build;
                continue;
            }
            if ext == "zip" || looks_converted(&f) {
                self.earlier = s;
            } else if game {
                self.c.japan = s;
            } else {
                self.c.dump = s;
                game = true;
            }
            self.page = Page::Game;
            self.ask(ctx);
        }
    }
}

/// whether a dropped folder is an earlier build rather than the arcade game (setup.py looks at it properly)
fn looks_converted(d: &Path) -> bool {
    !d.join("main").is_file() && ["", "data", "output/data"].iter().any(|s| d.join(s).join("menu.bin").is_file())
}

/// the last lines of `s` that say something
fn tail(s: &str, n: usize) -> String {
    let l: Vec<&str> = s.lines().filter(|l| !l.trim().is_empty()).collect();
    l[l.len().saturating_sub(n)..].join("\n")
}

impl eframe::App for App {
    fn update(&mut self, ctx: &egui::Context, _: &mut eframe::Frame) {
        self.take_status();
        if let Ok(r) = self.news_rx.try_recv() {
            self.news = Some(r).filter(|r| !r.version.is_empty());
        }
        self.take_events(ctx);
        self.take_dropped(ctx);
        if ctx.input(|i| i.viewport().close_requested()) && self.run.is_some() {
            ctx.send_viewport_cmd(egui::ViewportCommand::CancelClose);
            self.closing = true;
        }
        self.draw(ctx);
        #[cfg(debug_assertions)]
        shot(ctx);
    }

    /// presses for the tests (debug builds): FURA_SETUP_PRESS="seconds:x,y seconds:x,y"
    #[cfg(debug_assertions)]
    fn raw_input_hook(&mut self, ctx: &egui::Context, raw: &mut egui::RawInput) {
        let Ok(all) = std::env::var("FURA_SETUP_PRESS") else { return };
        let now = ctx.input(|i| i.time);
        let done = ctx.data(|d| d.get_temp::<usize>("press".into())).unwrap_or(0);
        // (each press takes three frames: there, down, up)
        if let Some((t, xy)) = all.split(' ').nth(done / 3).and_then(|s| s.split_once(':')) {
            if now >= t.parse().unwrap() && xy == "close" {
                ctx.send_viewport_cmd(egui::ViewportCommand::Close);
                ctx.data_mut(|d| d.insert_temp("press".into(), done + 3));
            } else if now >= t.parse().unwrap() {
                let (x, y) = xy.split_once(',').unwrap();
                let pos = egui::pos2(x.parse().unwrap(), y.parse().unwrap());
                raw.events.push(match done % 3 {
                    0 => egui::Event::PointerMoved(pos),
                    k => egui::Event::PointerButton { pos, button: egui::PointerButton::Primary, pressed: k == 1, modifiers: Default::default() },
                });
                ctx.data_mut(|d| d.insert_temp("press".into(), done + 1));
            }
            ctx.request_repaint();
        }
    }
}

/// a picture of the window for the tests (debug builds): FURA_SETUP_SHOT=file.ppm, after FURA_SETUP_SHOT_S seconds
#[cfg(debug_assertions)]
fn shot(ctx: &egui::Context) {
    let Ok(out) = std::env::var("FURA_SETUP_SHOT") else { return };
    let at: f64 = std::env::var("FURA_SETUP_SHOT_S").ok().and_then(|s| s.parse().ok()).unwrap_or(4.0);
    if ctx.input(|i| i.time) > at && ctx.data_mut(|d| !std::mem::replace(d.get_temp_mut_or_default::<bool>("shot".into()), true)) {
        ctx.send_viewport_cmd(egui::ViewportCommand::Screenshot(Default::default()));
    }
    let image = ctx.input(|i| i.raw.events.iter().find_map(|e| if let egui::Event::Screenshot { image, .. } = e { Some(image.clone()) } else { None }));
    if let Some(im) = image {
        let mut o = format!("P6 {} {} 255\n", im.size[0], im.size[1]).into_bytes();
        im.pixels.iter().for_each(|c| o.extend([c.r(), c.g(), c.b()]));
        std::fs::write(out, o).unwrap();
        std::process::exit(0);
    }
    ctx.request_repaint_after(std::time::Duration::from_millis(100));
}

fn main() {
    let size = |k: &str, d: [f32; 2]| std::env::var(k).ok().and_then(|v| v.split_once('x').and_then(|(w, h)| Some([w.parse().ok()?, h.parse().ok()?]))).unwrap_or(d);
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default().with_title("Fura3DXPlus Setup").with_app_id("fura3dxplus-setup").with_inner_size(size("FURA_SETUP_SIZE", [980.0, 680.0]))
            .with_min_inner_size([740.0, 500.0]).with_drag_and_drop(true)
            .with_icon(eframe::icon_data::from_png_bytes(include_bytes!("icon.png")).unwrap_or_default()), // (platform/switch/icon.jpg, smaller)
        ..Default::default()
    };
    // (without OpenGL, as in some virtual machines, eframe panics or returns an error: say so, a double-clicked program has no console)
    std::panic::set_hook(Box::new(|why| no_window(&why.to_string())));
    if let Err(e) = eframe::run_native("Fura3DXPlus Setup", options, Box::new(|cc| Ok(Box::new(App::new(cc))))) {
        no_window(&e.to_string());
    }
}

fn no_window(why: &str) {
    let how = if cfg!(windows) { "setup.bat" } else { "./setup.sh in a terminal" };
    let text = format!("This window stopped working. It needs a graphics driver with OpenGL.\n\nThe same setup works without it: start {how}, in this folder.\n\n{why}");
    eprintln!("{text}");
    rfd::MessageDialog::new().set_level(rfd::MessageLevel::Error).set_title("Fura3DXPlus Setup").set_description(text).show();
    std::process::exit(1);
}
