//! What the player chose, what that means for setup.py, and what still stands in the way.
use crate::worker::{Dump, Status, Tool};

pub const EDITIONS: [&str; 4] = ["full", "lite", "mini", "micro"];

pub fn platform_name(p: &str) -> &'static str {
    match p {
        "linux" => "Linux",
        "windows" => "Windows",
        "macos" => "macOS",
        "switch" => "Nintendo Switch",
        _ => "Android",
    }
}

#[derive(Clone)]
pub struct Choice {
    pub edition: &'static str,
    pub platforms: Vec<String>,
    pub dump: String,
    /// the other version: the Japan copy for the Gemballa cars, or an Export version not looked at yet (setup.py two_dumps)
    pub japan: String,
    /// data made by other tools: used as it is (only quick updates), or converted again
    pub keep: bool,
    pub convert_all: bool,
    pub no_media: bool,
    pub icon: Icon,
    pub data_inside: bool,
    pub vulkan: bool,
    pub mini: Mini,
}

#[derive(Clone, PartialEq)]
pub enum Icon {
    AsItIs,
    Fdx,
    Picture(String),
}

/// tools/mini.py's cuts
#[derive(Clone)]
pub struct Mini {
    pub scenery: &'static str,
    pub half_cars: bool,
    pub half_roads: bool,
    pub movies: bool,
    pub night: bool,
    pub all_ghosts: bool,
    pub kbps: u32,
}

impl Default for Choice {
    fn default() -> Self {
        let host = if cfg!(windows) { "windows" } else if cfg!(target_os = "macos") { "macos" } else { "linux" };
        Choice {
            edition: "full",
            platforms: vec![host.into()],
            dump: String::new(),
            japan: String::new(),
            keep: false,
            convert_all: false,
            no_media: false,
            icon: Icon::AsItIs,
            data_inside: true,
            vulkan: true,
            mini: Mini { scenery: "none", half_cars: true, half_roads: true, movies: false, night: false, all_ghosts: false, kbps: 64 },
        }
    }
}

/// what the main button would do
#[derive(Debug, PartialEq)]
pub enum Plan {
    /// setup.py's --mode, and what it means for the data in a few words
    Go(&'static str, &'static str),
    /// why not yet, and the page that helps
    Blocked(String, &'static str),
}

impl Choice {
    pub fn small(&self) -> bool {
        matches!(self.edition, "mini" | "micro")
    }

    /// the chosen platforms in the order of the list; Mini and Micro exist only for Android
    pub fn targets(&self, st: &Status) -> Vec<String> {
        if self.small() {
            return vec!["android".into()];
        }
        st.platforms.iter().filter(|p| self.platforms.contains(p)).cloned().collect()
    }

    fn data_step(&self, st: &Status) -> Option<&'static str> {
        let d = &st.data;
        let work = if self.keep { &d.work_kept } else { &d.work };
        if self.convert_all || !d.ready || matches!(work.as_str(), "full" | "old") {
            Some("Converts the game first.")
        } else if work == "quick" {
            Some("Updates the game's data first.")
        } else if !d.sources {
            Some("Reads the game's program first.")
        } else {
            None
        }
    }

    /// whether there is nothing to build from without the arcade game
    fn data_must(&self, st: &Status) -> bool {
        self.convert_all || !st.data.ready || !st.data.sources || self.work(st) == "full"
    }

    fn work<'a>(&self, st: &'a Status) -> &'a str {
        if self.keep { &st.data.work_kept } else { &st.data.work }
    }

    /// `data_only`: the game page's own button
    pub fn plan(&self, st: &Status, data_only: bool) -> Plan {
        let dump_ok = !st.dump.version.is_empty() && st.dump.problem.is_empty();
        let targets = self.targets(st);
        if !data_only && targets.is_empty() {
            return Plan::Blocked("Turn on at least one platform.".into(), "Build");
        }
        let step = self.data_step(st);
        if data_only || step.is_some() && (dump_ok || self.data_must(st)) {
            if !dump_ok {
                let why = if st.dump.problem.is_empty() { "Choose your game folder first." } else { "The game folder needs another look." };
                return Plan::Blocked(why.into(), "Game");
            }
            if !st.japan.problem.is_empty() {
                return Plan::Blocked("The second game folder needs another look.".into(), "Game");
            }
            if let Some(t) = missing(st, "data") {
                return Plan::Blocked(format!("{} is missing.", t.name), "Tools");
            }
        }
        if data_only {
            return Plan::Go("data", step.unwrap_or("The data is up to date. This makes the sources again."));
        }
        for p in &targets {
            if let Some(t) = missing(st, p) {
                return Plan::Blocked(format!("{}: {} is missing.", platform_name(p), t.name), "Tools");
            }
        }
        match step {
            Some(words) if dump_ok => Plan::Go("both", words),
            _ => Plan::Go("build", ""),
        }
    }

    pub fn args(&self, mode: &str, st: &Status) -> Vec<String> {
        let mut a: Vec<String> = ["--mode", mode, "--edition", self.edition, "-y"].map(String::from).to_vec();
        let mut add = |x: &[&str]| a.extend(x.iter().map(|s| s.to_string()));
        if matches!(mode, "data" | "both") {
            add(&["--gemballa", if self.japan.is_empty() { "none" } else { &self.japan }]);
            for (on, flag) in [(self.no_media, "--no-media"), (self.convert_all, "--full"), (self.keep && !self.convert_all, "--keep-data")] {
                if on {
                    add(&[flag]);
                }
            }
        }
        let targets = self.targets(st);
        if mode != "data" {
            add(&["--platforms", &targets.join(",")]);
        }
        if matches!(mode, "build" | "both") {
            if self.small() {
                let (m, half) = (&self.mini, |b| if b { "half" } else { "full" });
                add(&["--scenery", m.scenery, "--cars", half(m.half_cars), "--roads", half(m.half_roads), "--bgm-kbps", &m.kbps.to_string()]);
                add(&["--ghosts", if m.all_ghosts { "0" } else { "20" }]);
                add(&[if m.movies { "--movies" } else { "--no-movies" }, if m.night { "--night" } else { "--no-night" }]);
            }
            if targets.iter().any(|t| t == "switch") {
                match &self.icon {
                    Icon::AsItIs => {}
                    Icon::Fdx => add(&["--icon", "default"]),
                    Icon::Picture(p) => add(&["--icon", p]),
                }
            }
            if targets.iter().any(|t| t == "android") {
                add(&[if self.data_inside { "--embed" } else { "--no-embed" }]);
                if !self.vulkan {
                    add(&["--novk"]);
                }
            }
        }
        if matches!(mode, "data" | "both") {
            // (last and after "--": a folder's name may begin with a dash)
            add(&["--", &self.dump]);
        }
        a
    }
}

pub fn missing<'a>(st: &'a Status, platform: &str) -> Option<&'a Tool> {
    st.tools.get(platform)?.iter().find(|t| t.state == "missing")
}

pub fn fetches(st: &Status, platform: &str) -> bool {
    st.tools.get(platform).is_some_and(|l| l.iter().any(|t| t.state == "fetch"))
}

/// a found copy of the game in words
pub fn dump_words(d: &Dump) -> &'static str {
    match d.version.as_str() {
        "Export" => "Export version: English text",
        "Japan" => "Japan version: Japanese text, with the Gemballa cars",
        _ => "Not a version this project knows. It may still work, but expect problems.",
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn status(json: &str) -> Status {
        serde_json::from_str(json).unwrap()
    }
    const GOOD: &str = r#"{"platforms": ["linux", "switch", "android"], "dump": {"path": "/g", "version": "Export"},
        "data": {"ready": true, "sources": true, "work": "none", "work_kept": "none"},
        "tools": {"android": [{"name": "SDK", "state": "missing"}], "switch": [{"name": "devkitPro", "state": "fetch"}]}}"#;

    fn choice(p: &[&str]) -> Choice {
        Choice { platforms: p.iter().map(|s| s.to_string()).collect(), dump: "/g".into(), ..Default::default() }
    }

    #[test]
    fn plans() {
        let mut st = status(GOOD);
        assert_eq!(choice(&["linux", "switch"]).plan(&st, false), Plan::Go("build", ""));
        assert!(matches!(choice(&[]).plan(&st, false), Plan::Blocked(_, "Build")));
        assert!(matches!(choice(&["android"]).plan(&st, false), Plan::Blocked(_, "Tools")));
        st.data.work = "quick".into();
        assert!(matches!(choice(&["linux"]).plan(&st, false), Plan::Go("both", _)));
        // the game folder is gone: what is here can still be built, but not converted
        st.dump = Dump { problem: "gone".into(), ..Default::default() };
        assert_eq!(choice(&["linux"]).plan(&st, false), Plan::Go("build", ""));
        assert!(matches!(choice(&["linux"]).plan(&st, true), Plan::Blocked(_, "Game")));
        st.data.sources = false;
        assert!(matches!(choice(&["linux"]).plan(&st, false), Plan::Blocked(_, "Game")));
        // nothing is here yet
        assert!(matches!(choice(&["linux"]).plan(&status(r#"{"platforms": ["linux"]}"#), false), Plan::Blocked(_, "Game")));
    }

    #[test]
    fn earlier_data_is_kept_only_when_asked() {
        let mut st = status(GOOD);
        st.data.work = "old".into();
        st.data.work_kept = "quick".into();
        let mut c = choice(&["linux"]);
        assert_eq!(c.plan(&st, false), Plan::Go("both", "Converts the game first."));
        assert!(!c.args("both", &st).contains(&"--keep-data".to_string()));
        c.keep = true;
        assert_eq!(c.plan(&st, false), Plan::Go("both", "Updates the game's data first."));
        assert!(c.args("both", &st).contains(&"--keep-data".to_string()));
    }

    #[test]
    fn arguments() {
        let st = status(GOOD);
        let mut c = choice(&["switch", "linux"]);
        assert_eq!(c.args("build", &st).join(" "), "--mode build --edition full -y --platforms linux,switch");
        c.japan = "/j".into();
        c.icon = Icon::Fdx;
        assert_eq!(c.args("both", &st).join(" "), "--mode both --edition full -y --gemballa /j --platforms linux,switch --icon default -- /g");
        assert_eq!(c.args("data", &st).join(" "), "--mode data --edition full -y --gemballa /j -- /g");
        c.edition = "micro";
        assert_eq!(c.args("build", &st).join(" "), "--mode build --edition micro -y --platforms android --scenery none --cars half --roads half --bgm-kbps 64 --ghosts 20 --no-movies --no-night --embed");
    }
}
