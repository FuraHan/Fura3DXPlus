//! The four pages, the side menu and the bottom bar.
use crate::choice::{dump_words, fetches, missing, platform_name, Icon, Plan, EDITIONS};
use crate::theme::*;
use crate::worker;
use crate::{App, Ended, Page, VERSION};
use eframe::egui::{self, pos2, vec2, Align2, Color32, Rect, Sense, Ui, UiBuilder};

const L: Align2 = Align2::LEFT_CENTER;
const R: Align2 = Align2::RIGHT_CENTER;
const NAV_W: f32 = 200.0;
const GAP: f32 = 24.0;
const BAR_H: f32 = 60.0;

fn at(q: Rect, x: f32, y: f32) -> egui::Pos2 {
    q.min + vec2(x, y)
}

/// a row with a name (and a smaller line under it) and its choices at the right, or below when the window is narrow; the chosen one's number
fn options(ui: &mut Ui, name: &str, note: &str, items: &[(&str, bool)], id: &str) -> Option<usize> {
    let w = ui.available_width();
    let wide: Vec<f32> = items.iter().map(|(s, _)| (ui.painter().layout_no_wrap(s.to_string(), semi(13.0), INK).size().x + 30.0).max(76.0)).collect();
    let all: f32 = wide.iter().sum::<f32>() + 6.0 * (items.len() as f32 - 1.0);
    let below = all + 230.0 > w;
    let text_w = if below { w - 36.0 } else { w - all - 50.0 };
    let note_h = if note.is_empty() { 0.0 } else { height(ui, text_w, note, reg(13.0)) + 2.0 };
    let top = 44.0 + note_h;
    let q = row(ui, if below { top + 38.0 } else { top }, false);
    text(ui.painter(), at(q, 18.0, 22.0), L, name, semi(15.0), INK);
    wrapped(ui.painter(), at(q, 18.0, 35.0), text_w, note, reg(13.0), SOFT);
    let mut x = if below { q.left() + 18.0 } else { q.right() - 14.0 - all };
    let y = if below { q.bottom() - 39.0 } else { q.center().y - 15.0 };
    let mut hit = None;
    for (i, ((s, on), w)) in items.iter().zip(wide).enumerate() {
        if chip(ui, Rect::from_min_size(pos2(x, y), vec2(w, 30.0)), s, *on, (id, i)) {
            hit = Some(i);
        }
        x += w + 6.0;
    }
    hit
}

fn on_off(ui: &mut Ui, name: &str, note: &str, v: &mut bool) {
    if options(ui, name, note, &[("ON", *v), ("OFF", !*v)], name).is_some() {
        *v = !*v;
    }
}

/// a row that opens and closes the ones below it
fn fold(ui: &mut Ui, name: &str, open: &mut bool) {
    let q = row(ui, 38.0, false);
    if button(ui, q, name).clicked() {
        *open = !*open;
    }
    text(ui.painter(), at(q, 18.0, 19.0), L, name, semi(14.0), INK);
    triangle(ui.painter(), pos2(q.right() - 26.0, q.center().y), *open);
}

fn day(built: &str) -> &str {
    built.split(' ').next().unwrap_or("")
}

fn version(region: &str, gemballa: bool) -> String {
    let r = if region.is_empty() { "Converted" } else { region };
    if gemballa && region != "Japan" { format!("{r} + Gemballa") } else { r.into() }
}

fn clock(s: i64) -> String {
    match s {
        s if s >= 90 => format!("{} minutes", (s + 30) / 60),
        s if s > 60 => "1 minute".into(),
        _ => "less than a minute".into(),
    }
}

impl App {
    pub fn draw(&mut self, ctx: &egui::Context) {
        egui::CentralPanel::default().frame(egui::Frame::NONE).show(ctx, |ui| {
            let q = ui.max_rect();
            let left = NAV_W + GAP;
            let title = match self.page {
                Page::Game => "Your game",
                Page::Build => "Build",
                Page::Tools => "Tools",
                Page::Log => "Log",
            };
            backdrop(ui.painter(), q, title, left, VERSION);
            let bar = Rect::from_min_max(pos2(q.left() + 14.0, q.bottom() - BAR_H - 14.0), pos2(q.right() - 14.0, q.bottom() - 14.0));
            if self.closing {
                ui.disable();
            }
            self.side(ui, Rect::from_min_size(at(q, 0.0, TITLE_H + 12.0), vec2(NAV_W, 300.0)));
            let main = Rect::from_min_max(at(q, left, TITLE_H + 12.0), pos2(q.right(), bar.top() - 10.0));
            ui.scope_builder(UiBuilder::new().max_rect(main).id_salt("page"), |ui| {
                egui::ScrollArea::vertical().id_salt(title).auto_shrink(false).show(ui, |ui| {
                    egui::Frame::NONE.inner_margin(egui::Margin { right: 22, ..Default::default() }).show(ui, |ui| {
                        if self.root.is_none() || self.python.is_none() {
                            return self.not_ready(ui);
                        }
                        self.result(ui);
                        self.news(ui);
                        match self.page {
                            Page::Game => self.game(ui),
                            Page::Build => self.build(ui),
                            Page::Tools => self.tools(ui),
                            Page::Log => self.log_page(ui),
                        }
                        if self.run.is_some() && matches!(self.page, Page::Game | Page::Build) {
                            // (the choices stay readable but cannot be pressed: this lies over them)
                            ui.interact(ui.clip_rect().intersect(main), ui.id().with("busy"), Sense::click_and_drag());
                        }
                    });
                });
            });
            self.bar(ui, bar);
        });
        if self.closing {
            self.ask_close(ctx);
        }
    }

    fn side(&mut self, ui: &mut Ui, area: Rect) {
        let d = &self.st.data;
        let lacking = self.c.targets(&self.st).iter().filter(|p| missing(&self.st, p).is_some()).count();
        let notes = [
            if !self.known() { "Looking".into() } else if d.ready { version(&d.region, d.gemballa) } else { "Not converted yet".into() },
            if self.run.is_some() { "Working".into() } else { self.c.edition[..1].to_uppercase() + &self.c.edition[1..] },
            if lacking > 0 { "Something is missing".into() } else { String::new() },
            String::new(),
        ];
        for (i, page) in [Page::Game, Page::Build, Page::Tools, Page::Log].into_iter().enumerate() {
            let q = Rect::from_min_size(at(area, 0.0, i as f32 * 54.0), vec2(NAV_W, 50.0));
            plate(ui.painter(), q, page == self.page);
            if button(ui, q, ("nav", i)).clicked() {
                self.page = page;
            }
            let (name, p) = (format!("{page:?}"), ui.painter());
            if notes[i].is_empty() {
                text(p, at(q, 22.0, 25.0), L, &name, semi(17.0), INK);
            } else {
                text(p, at(q, 22.0, 17.0), L, &name, semi(17.0), INK);
                text(p, at(q, 22.0, 37.0), L, &notes[i], reg(12.5), if i == 2 { PEACH } else { SOFT });
            }
        }
    }

    fn not_ready(&mut self, ui: &mut Ui) {
        let s = if self.root.is_none() {
            "This program belongs in the setup's folder, beside setup.py. Unpack the whole package and start it from there."
        } else if cfg!(windows) {
            "Python 3.9 or newer was not found. Start setup.bat: it installs it for you. Then open this window again."
        } else {
            "Python 3.9 or newer was not found. Install it with your package manager (on a Mac: brew install python3), then open this window again."
        };
        let h = height(ui, ui.available_width() - 36.0, s, semi(15.0));
        let q = row(ui, h + 32.0, true);
        wrapped(ui.painter(), at(q, 18.0, 16.0), q.width() - 36.0, s, semi(15.0), INK);
    }

    /// how the last run ended, above every page until it is put away
    fn result(&mut self, ui: &mut Ui) {
        let Some(e) = &self.ended else { return };
        let away;
        match e {
            Ended::Bad { text: s, log } => {
                let w = ui.available_width() - 36.0;
                let h = height(ui, w, s, reg(13.5));
                let q = row(ui, h + 82.0, true);
                text(ui.painter(), at(q, 18.0, 22.0), L, if s.starts_with("Stopped") { "STOPPED" } else { "IT DID NOT FINISH" }, semi(15.0), INK);
                wrapped(ui.painter(), at(q, 18.0, 38.0), w, s, reg(13.5), INK);
                let y = q.bottom() - 21.0;
                away = link(ui, pos2(q.right() - 18.0, y), "Close").clicked();
                if link(ui, pos2(q.right() - 80.0, y), "Open the log").clicked() {
                    if log.is_empty() { self.page = Page::Log } else { worker::open(log.as_ref()) }
                }
            }
            Ended::Good { mode, targets, edition } => {
                let lite = matches!(*edition, "lite" | "micro");
                let words = match mode.as_str() {
                    "adopt" => "The earlier build's data is here. The next build matches it to this version: that takes about a minute.",
                    "tools" => "The tools are checked.",
                    "update" => "The new version is here. Close this window and start the setup again.",
                    "data" => "The game's data is ready.",
                    _ => "What to do with it:",
                };
                let q = row(ui, 62.0, true);
                check(ui.painter(), at(q, 26.0, 21.0), 13.0, 2.4, GREEN);
                text(ui.painter(), at(q, 42.0, 21.0), L, "FINISHED", semi(15.0), INK);
                away = link(ui, pos2(q.right() - 18.0, q.top() + 21.0), "Close").clicked();
                let s = fit(ui.painter(), words, &reg(13.5), q.width() - 36.0);
                text(ui.painter(), at(q, 18.0, 44.0), L, &s, reg(13.5), INK);
                let out = self.root.clone().unwrap().join("output");
                for t in targets {
                    let here = *t == self.st.host;
                    let app = if lite { "Fura3DXPlusLite" } else { "Fura3DXPlus" };
                    let s = match t.as_str() {
                        _ if here => "Start the game on this computer.".into(),
                        "switch" => format!("Copy {app}.nro and the folder output/data to the card, into switch/{app}/. The folder must be called data there."),
                        "android" if self.c.data_inside => "Copy the .apk to the phone and open it there. The game's data is inside.".into(),
                        "android" => "Copy the .apk and the data zip to the phone. Install the app and choose IMPORT GAME DATA in it.".to_string(),
                        _ => "Copy the folder output, with data in it, to that computer and start the game from its folder there.".into(),
                    };
                    let w = ui.available_width() - 226.0;
                    let q = row(ui, (height(ui, w, &s, reg(13.0)) + 42.0).max(54.0), false);
                    let mid = q.center().y;
                    sign(ui.painter(), t, pos2(q.left() + 40.0, mid), 21.0, INK);
                    text(ui.painter(), at(q, 74.0, 17.0), L, platform_name(t), semi(15.0), INK);
                    wrapped(ui.painter(), at(q, 74.0, 29.0), w, &s, reg(13.0), SOFT);
                    let b = Rect::from_center_size(pos2(q.right() - 78.0, mid), vec2(124.0, 34.0));
                    if pill(ui, b, if here { "Play" } else { "Open folder" }, here, 14.0).clicked() {
                        if here {
                            if let Err(e) = worker::play(self.root.as_ref().unwrap(), lite) {
                                self.log.push(format!("The game did not start: {e}"));
                                self.page = Page::Log;
                            }
                        } else {
                            worker::open(&out.join(if lite { "lite" } else { "" }).join(t));
                        }
                    }
                }
            }
        }
        if away {
            self.ended = None;
        }
        ui.add_space(8.0);
    }

    /// a newer release, on the pages where it does not stand in the way of a build
    fn news(&mut self, ui: &mut Ui) {
        let Some(n) = self.news.clone() else { return };
        if self.run.is_some() || matches!(self.page, Page::Log) {
            return;
        }
        let s = if n.git { "This folder is a git checkout: get it with git pull." } else { "Your game, data and saves stay as they are." };
        let q = row(ui, 62.0, true);
        text(ui.painter(), at(q, 18.0, 21.0), L, &format!("VERSION {} IS OUT", n.version), semi(15.0), INK);
        let s = fit(ui.painter(), s, &reg(13.0), q.width() - 330.0);
        text(ui.painter(), at(q, 18.0, 43.0), L, &s, reg(13.0), INK);
        let x = if n.git { q.right() - 18.0 } else { q.right() - 158.0 };
        if link(ui, pos2(x, q.center().y), "Later").clicked() {
            self.news = None;
        }
        if link(ui, pos2(x - 60.0, q.center().y), "What is new").clicked() {
            worker::open(n.page.as_ref());
        }
        if !n.git && pill(ui, Rect::from_center_size(pos2(q.right() - 76.0, q.center().y), vec2(124.0, 36.0)), "Update", true, 15.0).clicked() {
            let ctx = ui.ctx().clone();
            self.start("update", ["--mode", "update"].map(String::from).to_vec(), &ctx);
        }
        ui.add_space(8.0);
    }

    // ---------------------------------------------------------------------------------------------------------------- Game
    fn game(&mut self, ui: &mut Ui) {
        let ctx = ui.ctx().clone();
        let mut ask = false;
        if self.st.earlier.found {
            self.earlier_build(ui, &ctx);
        }

        let d = self.st.dump.clone();
        let words = if d.version.is_empty() { "" } else { dump_words(&d) };
        let note = "The folder with a file called main and a folder called data. Have both versions? Start with either one.";
        ask |= folder(ui, "GAME FOLDER", note, &mut self.c.dump, &d.problem, words, false);

        // (the other version: setup.py puts the two in their places, whichever came first)
        let j = self.st.japan.clone();
        let (name, note) = if d.version == "Japan" {
            ("EXPORT VERSION (OPTIONAL)", "With it the game is in English, and this Japan version gives it the three Gemballa cars.")
        } else {
            ("JAPAN VERSION (OPTIONAL)", "Adds the three Gemballa cars to the English version.")
        };
        let ok = if j.path.is_empty() { "" } else { "Japan version: its Gemballa cars are added" };
        ask |= folder(ui, name, note, &mut self.c.japan, &j.problem, ok, true);
        if j.path.is_empty() && !self.st.other.path.is_empty() {
            let q = row(ui, 42.0, false);
            let s = fit(ui.painter(), &format!("Found one: {}", self.st.other.path), &reg(13.0), q.width() - 120.0);
            text(ui.painter(), at(q, 18.0, 21.0), L, &s, reg(13.0), INK);
            if link(ui, pos2(q.right() - 18.0, q.center().y), "Use it").clicked() {
                self.c.japan = self.st.other.path.clone();
                ask = true;
            }
        }
        if ask {
            self.ask(&ctx);
        }
        self.converted(ui, &ctx);
        self.already(ui, &ctx);
        fold(ui, "ADVANCED", &mut self.advanced);
        if self.advanced {
            on_off(ui, "SKIP MUSIC AND MOVIES", "Faster, for a test. The game is silent without them.", &mut self.c.no_media);
            on_off(ui, "CONVERT EVERYTHING AGAIN", "Only when something went wrong with the data. It takes a long time.", &mut self.c.convert_all);
        }
    }

    fn converted(&mut self, ui: &mut Ui, ctx: &egui::Context) {
        let d = self.st.data.clone();
        if !self.known() {
            return;
        }
        let from = if d.built.is_empty() { String::new() } else { format!(", from {}", day(&d.built)) };
        let state = match (d.ready, d.work.as_str()) {
            (false, _) => "Not converted yet. The first build does it, and it takes a while.".to_string(),
            (true, "full") if d.region.is_empty() => "It is not complete. The next build converts it.".into(),
            (true, "full") => "It was made from another copy of the game than the one above. The next build converts it again.".into(),
            (true, "old") => format!("{}{from}. Another version of the setup made it.", version(&d.region, d.gemballa)),
            (true, "quick") => format!("{}{from}. A quick update is waiting: the next build does it.", version(&d.region, d.gemballa)),
            _ => format!("{}{from}, up to date.", version(&d.region, d.gemballa)),
        };
        let w = ui.available_width() - 176.0;
        let gone = d.ready && d.gemballa && d.region != "Japan" && self.c.japan.is_empty();
        let warn = if gone { "Without the Japan version, the next update takes the Gemballa cars out." } else { "" };
        let (h, h2) = (height(ui, w, &state, reg(13.0)), if gone { height(ui, w, warn, semi(13.0)) + 3.0 } else { 0.0 });
        let q = row(ui, h + h2 + 46.0, false);
        text(ui.painter(), at(q, 18.0, 21.0), L, "CONVERTED DATA", semi(15.0), INK);
        wrapped(ui.painter(), at(q, 18.0, 34.0), w, &state, reg(13.0), INK);
        wrapped(ui.painter(), at(q, 18.0, 37.0 + h), w, warn, semi(13.0), PEACH);
        let b = Rect::from_center_size(pos2(q.right() - 76.0, q.center().y), vec2(124.0, 36.0));
        if self.st.dump.problem.is_empty() && !self.st.dump.version.is_empty() && pill(ui, b, if d.ready { "Update" } else { "Convert" }, false, 14.0).clicked() {
            self.press(ctx, true);
        }
        if d.ready && d.work == "old" {
            let note = "Using it as it is takes a minute; a few new pictures may be missing. Converting again takes much longer.";
            if let Some(i) = options(ui, "THIS DATA", note, &[("USE IT", self.c.keep), ("CONVERT AGAIN", !self.c.keep)], "keep") {
                self.c.keep = i == 0;
            }
        }
    }

    /// an earlier build's data, so that nobody converts twice
    fn already(&mut self, ui: &mut Ui, ctx: &egui::Context) {
        let e = self.st.earlier.clone();
        let mut chosen = None;
        let w = ui.available_width() - 36.0;
        let note = "Take the data from an earlier build (its folder, or the data zip for Android) and nothing is converted twice. The earlier build stays as it is.";
        let h = height(ui, w - 240.0, note, reg(13.0));
        let q = row(ui, h + 46.0, false);
        text(ui.painter(), at(q, 18.0, 21.0), L, "ALREADY CONVERTED?", semi(15.0), INK);
        wrapped(ui.painter(), at(q, 18.0, 34.0), w - 240.0, note, reg(13.0), SOFT);
        let y = q.center().y - 18.0;
        if pill(ui, Rect::from_min_size(pos2(q.right() - 234.0, y), vec2(106.0, 36.0)), "Folder", false, 14.0).clicked() {
            chosen = rfd::FileDialog::new().set_title("An earlier build of the game").pick_folder();
        }
        if pill(ui, Rect::from_min_size(pos2(q.right() - 120.0, y), vec2(106.0, 36.0)), "Data zip", false, 14.0).clicked() {
            chosen = rfd::FileDialog::new().set_title("The data zip of an earlier build").add_filter("Data zip", &["zip"]).pick_file();
        }
        if let Some(p) = chosen {
            self.earlier = p.to_string_lossy().into_owned();
            self.ask(ctx);
        }
        if !e.found {
            self.earlier_build(ui, ctx);
        }
    }

    /// the earlier build that was chosen, or found beside this folder
    fn earlier_build(&mut self, ui: &mut Ui, ctx: &egui::Context) {
        let e = self.st.earlier.clone();
        if e.path.is_empty() {
            return;
        }
        let w = ui.available_width() - 36.0;
        let mut lines = vec![(fit(ui.painter(), &e.path, &reg(13.0), w - 160.0), SOFT)];
        if e.problem.is_empty() {
            let from = e.built.as_deref().map(|b| format!(", from {}", day(b))).unwrap_or_default();
            lines.push((format!("{}{from}, {:.1} GB", version(&e.region, e.gemballa), e.size as f64 / 1e9), INK));
            if !e.comes.is_empty() {
                let names: Vec<&str> = e.comes.iter().map(|c| match c.as_str() { "save" => "saves", "dlc" => "DLC", _ => "mods" }).collect();
                lines.push((format!("Its {} come along.", names.join(" and ")), INK));
            }
            if self.st.data.ready {
                lines.push(("It replaces the data that is here now.".into(), PEACH));
            }
        } else {
            lines.push((e.problem.clone(), PEACH));
        }
        let tw = w - 150.0;
        let hs: Vec<f32> = lines.iter().map(|(s, _)| height(ui, tw, s, reg(13.0)) + 3.0).collect();
        let q = row(ui, hs.iter().sum::<f32>() + 44.0, e.problem.is_empty());
        text(ui.painter(), at(q, 18.0, 20.0), L, if e.found { "AN EARLIER BUILD IS BESIDE THIS FOLDER" } else { "THE EARLIER BUILD" }, semi(14.0), INK);
        let mut y = 32.0;
        for ((s, c), h) in lines.iter().zip(hs) {
            wrapped(ui.painter(), at(q, 18.0, y), tw, s, reg(13.0), *c);
            y += h;
        }
        if e.problem.is_empty() && pill(ui, Rect::from_center_size(pos2(q.right() - 76.0, q.center().y), vec2(124.0, 38.0)), "Take it", true, 15.0).clicked() {
            self.adopt(ctx);
        }
    }

    // --------------------------------------------------------------------------------------------------------------- Build
    fn build(&mut self, ui: &mut Ui) {
        let c = &mut self.c;
        let note = match c.edition {
            "full" => "Every feature of this fork.",
            "lite" => "Super3DX+ as it is, with only the fixes for each platform.",
            "mini" => "Experimental. Full with smaller data, for phones with little space. Android only.",
            _ => "Experimental. Lite with smaller data, for phones with little space. Android only.",
        };
        let items: Vec<(String, bool)> = EDITIONS.iter().map(|e| (e.to_uppercase(), *e == c.edition)).collect();
        let items: Vec<(&str, bool)> = items.iter().map(|(s, on)| (s.as_str(), *on)).collect();
        if let Some(i) = options(ui, "EDITION", note, &items, "edition") {
            c.edition = EDITIONS[i];
        }
        ui.add_space(6.0);
        let targets = c.targets(&self.st);
        for p in self.st.platforms.clone() {
            if c.small() && p != "android" {
                continue;
            }
            let on = targets.contains(&p);
            // (while it works: this platform's place among the builds, and the one under way)
            let now = self.run.as_ref().map(|r| (r.targets.iter().position(|t| *t == p), r.building()));
            let at_work = matches!(now, Some((Some(i), Some(n))) if i == n);
            let built = self.st.builds.get(c.edition).and_then(|b| b.get(&p));
            let (state, col) = if let Some((place, at)) = now {
                let s = match (place, at) {
                    (None, _) => "Not in this build",
                    (Some(i), Some(n)) if i < n => "Finished",
                    (Some(i), Some(n)) if i == n => "Working on it",
                    _ => "Waiting",
                };
                (s.into(), if place.is_some() { INK } else { SOFT })
            } else if let Some(t) = missing(&self.st, &p) {
                (format!("{} is missing", t.name), PEACH)
            } else if let Some(b) = built {
                (format!("Built {}", day(b)), INK)
            } else if fetches(&self.st, &p) {
                ("Its tools are downloaded first".into(), INK)
            } else {
                ("Ready to build".into(), INK)
            };
            let note = match p.as_str() {
                p if p == self.st.host => "This computer",
                "switch" => "A Switch that runs homebrew",
                "android" => "Phones and handhelds, 64-bit",
                _ => "64-bit",
            };
            let q = row(ui, 54.0, at_work);
            let mid = q.center().y;
            sign(ui.painter(), &p, pos2(q.left() + 40.0, mid), 21.0, INK);
            text(ui.painter(), at(q, 74.0, 18.0), L, platform_name(&p), semi(16.0), INK);
            let bare = c.small() || now.is_some(); // (no choice here: the edition's only platform, or a build under way)
            let side = if bare { 18.0 } else { 192.0 };
            let room = q.width() - 262.0;
            if room > 330.0 {
                text(ui.painter(), at(q, 74.0, 38.0), L, note, reg(12.5), SOFT);
                text(ui.painter(), pos2(q.right() - side, mid), R, &state, semi(13.0), col);
            } else {
                let s = fit(ui.painter(), &state, &reg(12.5), room + 60.0);
                text(ui.painter(), at(q, 74.0, 38.0), L, &s, reg(12.5), col);
            }
            if bare {
                continue;
            }
            for (i, (s, v)) in [("ON", true), ("OFF", false)].into_iter().enumerate() {
                let b = Rect::from_min_size(pos2(q.right() - 174.0 + i as f32 * 82.0, mid - 15.0), vec2(76.0, 30.0));
                if chip(ui, b, s, on == v, ("platform", &p)) {
                    c.platforms.retain(|x| *x != p);
                    if v {
                        c.platforms.push(p.clone());
                    }
                }
            }
        }
        ui.add_space(6.0);
        if targets.iter().any(|t| t == "switch") {
            let name = match &c.icon {
                Icon::Picture(p) => format!("Your picture: {}", p.rsplit(['/', '\\']).next().unwrap_or("")),
                Icon::Fdx => "The black FDX sign.".into(),
                Icon::AsItIs => "The icon of your last build, or the black FDX sign.".into(),
            };
            let items = [("AS IT IS", c.icon == Icon::AsItIs), ("FDX", c.icon == Icon::Fdx), ("MY PICTURE", matches!(c.icon, Icon::Picture(_)))];
            match options(ui, "SWITCH ICON", &name, &items, "icon") {
                Some(0) => c.icon = Icon::AsItIs,
                Some(1) => c.icon = Icon::Fdx,
                Some(_) => {
                    if let Some(f) = rfd::FileDialog::new().set_title("A picture for the icon").add_filter("Pictures", &["png", "jpg", "jpeg", "webp"]).pick_file() {
                        c.icon = Icon::Picture(f.to_string_lossy().into_owned());
                    }
                }
                None => {}
            }
        }
        if targets.iter().any(|t| t == "android") {
            on_off(ui, "GAME DATA INSIDE THE APP", if c.data_inside { "One big file, ready to play." } else { "A small app and a data zip that it imports." }, &mut c.data_inside);
            if let Some(i) = options(ui, "ANDROID GRAPHICS", "OpenGL ES only for a phone on which Vulkan does not work.", &[("VULKAN", c.vulkan), ("OPENGL ES", !c.vulkan)], "gfx") {
                c.vulkan = i == 0;
            }
        }
        if c.small() {
            fold(ui, "WHAT IS LEFT OUT OF THE DATA", &mut self.smaller);
            if self.smaller {
                let m = &mut c.mini;
                let sc = ["none", "half", "full"];
                if let Some(i) = options(ui, "BUILDINGS ALONG THE ROAD", "", &[("NONE", m.scenery == "none"), ("HALF SIZE", m.scenery == "half"), ("ALL", m.scenery == "full")], "scenery") {
                    m.scenery = sc[i];
                }
                for (name, v) in [("CAR PICTURES", &mut m.half_cars), ("ROAD PICTURES", &mut m.half_roads)] {
                    if let Some(i) = options(ui, name, "", &[("HALF SIZE", *v), ("FULL SIZE", !*v)], name) {
                        *v = i == 0;
                    }
                }
                let rates = [("48", 48), ("64", 64), ("96", 96), ("AS IT IS", 0)];
                if let Some(i) = options(ui, "MUSIC, KBIT/S", "", &rates.map(|(s, k)| (s, m.kbps == k)), "kbps") {
                    m.kbps = rates[i].1;
                }
                on_off(ui, "MOVIES", "", &mut m.movies);
                on_off(ui, "NIGHT MAPS", "", &mut m.night);
                on_off(ui, "ALL STARTER GHOSTS", "", &mut m.all_ghosts);
            }
        }
    }

    // --------------------------------------------------------------------------------------------------------------- Tools
    fn tools(&mut self, ui: &mut Ui) {
        let mut groups = vec!["data".to_string()];
        groups.extend(self.st.platforms.iter().cloned());
        for g in groups {
            let used = g == "data" || self.c.targets(&self.st).contains(&g);
            for t in self.st.tools.get(&g).into_iter().flatten() {
                let bad = t.state == "missing";
                let w = ui.available_width() - 36.0;
                let nh = if bad { height(ui, w, &t.note, reg(13.0)) + 4.0 } else { 0.0 };
                let ch = if bad && !t.cmd.is_empty() { 38.0 } else { 0.0 };
                let q = row(ui, 38.0 + nh + ch, bad && used);
                let p = ui.painter().clone();
                text(&p, at(q, 18.0, 19.0), L, &t.name, semi(15.0), INK);
                let kind = if g == "data" { "Every platform" } else { platform_name(&g) };
                if q.width() > 540.0 {
                    text(&p, at(q, q.width() * 0.46, 19.0), L, kind, reg(13.0), SOFT);
                }
                let r = pos2(q.right() - 18.0, q.top() + 19.0);
                match t.state.as_str() {
                    "found" => {
                        let s = text(&p, r, R, "Found", semi(13.5), INK);
                        check(&p, pos2(s.left() - 15.0, r.y), 11.0, 2.2, GREEN);
                    }
                    "fetch" => {
                        text(&p, r, R, "The setup downloads it", semi(13.5), INK);
                    }
                    _ => {
                        text(&p, r, R, if used { "Missing" } else { "Not here" }, semi(13.5), if used { PEACH } else { SOFT });
                        wrapped(&p, at(q, 18.0, 35.0), w, &t.note, reg(13.0), INK);
                    }
                }
                if ch > 0.0 {
                    let k = Rect::from_min_size(at(q, 18.0, q.height() - 38.0), vec2(w - 70.0, 28.0));
                    fill(&p, k, 0, black(0.55));
                    let f = egui::FontId::monospace(12.5);
                    p.text(pos2(k.left() + 10.0, k.center().y), L, fit(&p, &t.cmd, &f, k.width() - 20.0), f, INK);
                    if link(ui, pos2(q.right() - 18.0, k.center().y), "Copy").clicked() {
                        ui.ctx().copy_text(t.cmd.clone());
                    }
                }
            }
        }
    }

    fn log_page(&mut self, ui: &mut Ui) {
        let q = row(ui, 38.0, false);
        let s = if self.log.is_empty() { "Nothing has run yet." } else { "What the setup said" };
        text(ui.painter(), at(q, 18.0, 19.0), L, s, semi(14.0), INK);
        if link(ui, pos2(q.right() - 18.0, q.center().y), "Open the folder").clicked() {
            let d = self.root.clone().unwrap().join("build").join("logs");
            let _ = std::fs::create_dir_all(&d);
            worker::open(&d);
        }
        if !self.log.is_empty() && link(ui, pos2(q.right() - 140.0, q.center().y), "Copy all").clicked() {
            ui.ctx().copy_text(self.log.join("\n"));
        }
        if self.log.is_empty() {
            return;
        }
        let h = (ui.clip_rect().bottom() - ui.cursor().top() - 4.0).max(160.0);
        let (q, _) = ui.allocate_exact_size(vec2(ui.available_width(), h), Sense::hover());
        fill(ui.painter(), q, 0, Color32::from_rgb(0x16, 0x16, 0x16));
        ui.scope_builder(UiBuilder::new().max_rect(q.shrink2(vec2(12.0, 8.0))), |ui| {
            let f = egui::FontId::monospace(12.5);
            let line = ui.fonts(|x| x.row_height(&f));
            ui.spacing_mut().item_spacing.y = 1.0;
            egui::ScrollArea::both().id_salt("lines").auto_shrink(false).stick_to_bottom(true).show_rows(ui, line, self.log.len(), |ui, range| {
                for l in &self.log[range] {
                    let l = if l.is_empty() { " " } else { l };
                    ui.add(egui::Label::new(egui::RichText::new(l).font(f.clone()).color(SOFT)).selectable(true).extend());
                }
            });
        });
    }

    // ---------------------------------------------------------------------------------------------------------- bottom bar
    /// the main button: starts what is chosen, or leads to what is still open
    fn press(&mut self, ctx: &egui::Context, data_only: bool) {
        match self.c.plan(&self.st, data_only) {
            Plan::Go(mode, _) => self.go(mode, ctx),
            Plan::Blocked(_, page) => {
                self.page = match page {
                    "Game" => Page::Game,
                    "Tools" => Page::Tools,
                    _ => Page::Build,
                }
            }
        }
    }

    fn bar(&mut self, ui: &mut Ui, q: Rect) {
        bottom_bar(ui.painter(), q);
        let p = ui.painter().clone();
        let ctx = ui.ctx().clone();
        let b = Rect::from_min_max(pos2(q.right() - 226.0, q.top() + 9.0), pos2(q.right() - 14.0, q.bottom() - 9.0));
        let (x, mid, room) = (q.left() + 22.0, q.center().y, b.left() - q.left() - 44.0);

        if let Some(r) = &self.run {
            let (cur, total, msg) = &r.step;
            let frac = r.bar.as_ref().map(|b| b.0);
            let el = r.since.elapsed().as_secs();
            let right = match &r.bar {
                Some((_, left, _)) if *left >= 0 => format!("about {} left", clock(*left)),
                _ => format!("{}:{:02}", el / 60, el % 60),
            };
            let rw = text(&p, pos2(x + room, mid - 12.0), R, &right, reg(13.0), INK).width();
            let mut s = match r.building() {
                Some(i) => format!("Building {}", platform_name(&r.targets[i])),
                None => msg.trim_end_matches('.').to_string(),
            };
            if *total > 1 {
                s = format!("Step {cur} of {total}: {s}");
            }
            if let Some((_, _, l)) = r.bar.as_ref().filter(|b| !b.2.is_empty()) {
                s = format!("{s}, {l}");
            }
            if r.stopping {
                s = "Stopping".into();
            }
            let s = fit(&p, &s, &semi(14.0), room - rw - 16.0);
            text(&p, pos2(x, mid - 12.0), L, &s, semi(14.0), INK);
            let t = Rect::from_min_size(pos2(x, mid + 6.0), vec2(room, 11.0));
            fill(&p, t, 0, Color32::from_rgb(0x0c, 0x0c, 0x0c));
            let steps = (*total).max(1) as f32;
            let done = ((cur.saturating_sub(1)) as f32 + frac.unwrap_or(0.0)) / steps;
            fill(&p, Rect::from_min_size(t.min, vec2(room * done, 11.0)), 0, ORANGE);
            if frac.is_none() {
                // (nothing to count: a light runs through this step's part)
                let (from, w) = (t.left() + room * done, room / steps);
                let k = ((ctx.input(|i| i.time) * 0.6) % 1.0) as f32;
                let a = from + w * k;
                fill(&p, Rect::from_min_max(pos2(a, t.top()), pos2((a + w * 0.18).min(from + w), t.bottom())), 0, ORANGE);
                ctx.request_repaint_after(std::time::Duration::from_millis(40));
            }
            if !r.stopping && pill(ui, b, "Stop", false, 16.0).clicked() {
                self.stop();
            }
            return;
        }
        if self.root.is_none() || self.python.is_none() {
            return;
        }
        if !self.known() {
            text(&p, pos2(x, mid), L, "Looking at what is here", semi(15.0), INK);
            return;
        }
        let say = |s: &str, sub: &str| {
            let (a, c) = if sub.is_empty() { (0.0, INK) } else { (-9.0, INK) };
            text(&p, pos2(x, mid + a), L, &fit(&p, s, &semi(15.0), room), semi(15.0), c);
            text(&p, pos2(x, mid + 11.0), L, &fit(&p, sub, &reg(13.0), room), reg(13.0), SOFT);
        };
        let targets = self.c.targets(&self.st);
        let names: Vec<&str> = targets.iter().map(|t| platform_name(t)).collect();
        let edition = self.c.edition[..1].to_uppercase() + &self.c.edition[1..];
        match self.page {
            Page::Game => {
                let ok = !self.st.dump.version.is_empty() && self.st.dump.problem.is_empty();
                if ok || self.st.data.ready {
                    say("Next: choose what to build", "");
                    if pill(ui, b, "Go to Build", true, 16.0).clicked() {
                        self.page = Page::Build;
                    }
                } else {
                    say("Choose your game folder", "You can also drop it on this window.");
                }
            }
            Page::Tools => {
                let get = ["data".to_string()].iter().chain(&targets).any(|t| fetches(&self.st, t));
                if get {
                    say("The setup downloads what it can", "It does so before a build too.");
                    if pill(ui, b, "Get them now", true, 16.0).clicked() {
                        self.go("tools", &ctx);
                    }
                } else {
                    let lack = targets.iter().find(|t| missing(&self.st, t).is_some());
                    say(&lack.map_or("Everything for your choice is here".into(), |t| format!("{} needs something from you", platform_name(t))), "");
                    if pill(ui, b, "Check again", false, 16.0).clicked() {
                        self.ask(&ctx);
                    }
                }
            }
            _ => match self.c.plan(&self.st, false) {
                Plan::Go(_, first) => {
                    say(&format!("{edition}: {}", names.join(", ")), first);
                    if pill(ui, b, "Build", true, 18.0).clicked() {
                        self.press(&ctx, false);
                    }
                }
                Plan::Blocked(why, page) => {
                    say(&why, "");
                    if page != "Build" && pill(ui, b, &format!("Go to {page}"), true, 16.0).clicked() {
                        self.press(&ctx, false);
                    }
                }
            },
        }
    }

    fn ask_close(&mut self, ctx: &egui::Context) {
        let all = ctx.screen_rect();
        egui::Area::new("close".into()).order(egui::Order::Foreground).fixed_pos(all.min).show(ctx, |ui| {
            ui.allocate_rect(all, Sense::click());
            fill(ui.painter(), all, 0, black(0.6));
            let q = Rect::from_center_size(all.center(), vec2(460.0, 168.0));
            bottom_bar(ui.painter(), q);
            if self.run.as_ref().is_some_and(|r| r.stopping) {
                text(ui.painter(), q.center(), Align2::CENTER_CENTER, "Stopping", semi(18.0), INK);
                return;
            }
            text(ui.painter(), at(q, 26.0, 36.0), L, "The setup is still working", semi(18.0), INK);
            wrapped(ui.painter(), at(q, 26.0, 56.0), 408.0, "Stop it and close the window? What is finished stays.", reg(14.0), INK);
            let y = q.bottom() - 62.0;
            if pill(ui, Rect::from_min_size(pos2(q.left() + 26.0, y), vec2(196.0, 42.0)), "Stop and close", false, 15.0).clicked() {
                self.stop();
            }
            if pill(ui, Rect::from_min_size(pos2(q.right() - 222.0, y), vec2(196.0, 42.0)), "Keep working", true, 15.0).clicked() {
                self.closing = false;
            }
        });
    }
}

/// a folder of the game: its field, what is in it, and whether it changed
fn folder(ui: &mut Ui, name: &str, note: &str, path: &mut String, problem: &str, good: &str, optional: bool) -> bool {
    let w = ui.available_width() - 36.0;
    let (line, col) = if problem.is_empty() { (good, INK) } else { (problem, PEACH) };
    let (nh, lh) = (height(ui, w, note, reg(13.0)), if line.is_empty() { 0.0 } else { height(ui, w - 90.0, line, semi(13.0)) + 10.0 });
    let q = row(ui, 34.0 + nh + 48.0 + lh, false);
    text(ui.painter(), at(q, 18.0, 21.0), L, name, semi(15.0), INK);
    wrapped(ui.painter(), at(q, 18.0, 34.0), w, note, reg(13.0), SOFT);
    let e = Rect::from_min_size(at(q, 18.0, 42.0 + nh), vec2(w - 114.0, 32.0));
    fill(ui.painter(), e, 0, black(0.55));
    let mut changed = false;
    let field = egui::TextEdit::singleline(path).frame(false).font(reg(14.0)).text_color(INK).vertical_align(egui::Align::Center).id_salt(name)
        .hint_text(egui::RichText::new("Drop the folder here, or choose it").color(white(0.6)));
    // (a child of its own: Ui::put would move the next row up under this field)
    let r = ui.new_child(UiBuilder::new().max_rect(e.shrink2(vec2(10.0, 2.0))).id_salt(name)).add_sized(vec2(e.width() - 20.0, 28.0), field);
    changed |= r.lost_focus();
    if pill(ui, Rect::from_min_size(pos2(e.right() + 12.0, e.top() - 2.0), vec2(102.0, 36.0)), "Choose", false, 14.0).clicked() {
        let mut d = rfd::FileDialog::new().set_title("The folder with main and data in it");
        if std::path::Path::new(path.as_str()).is_dir() {
            d = d.set_directory(path.as_str());
        }
        if let Some(p) = d.pick_folder() {
            *path = p.to_string_lossy().into_owned();
            changed = true;
        }
    }
    if !line.is_empty() {
        let y = e.bottom() + 9.0;
        if problem.is_empty() {
            check(ui.painter(), pos2(q.left() + 25.0, y + 8.0), 10.0, 2.0, GREEN);
        }
        wrapped(ui.painter(), pos2(q.left() + if problem.is_empty() { 38.0 } else { 18.0 }, y), w - 90.0, line, semi(13.0), col);
        if optional && !path.is_empty() && link(ui, pos2(q.right() - 18.0, y + 8.0), "Remove").clicked() {
            path.clear();
            changed = true;
        }
    }
    changed
}
