//! Runs setup.py and reads what it says. setup.py does all the work; this app only shows choices and progress.
use eframe::egui;
use serde::Deserialize;
use std::collections::BTreeMap;
use std::io::{BufRead, BufReader, Read};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::mpsc::Sender;
use std::thread;

#[derive(Debug, Default, Clone, Deserialize)]
#[serde(default)]
pub struct Status {
    pub host: String,
    pub platforms: Vec<String>,
    pub dump: Dump,
    pub japan: Dump,
    pub other: Dump,
    pub data: Data,
    pub earlier: Earlier,
    pub builds: BTreeMap<String, BTreeMap<String, String>>,
    pub tools: BTreeMap<String, Vec<Tool>>,
}

#[derive(Debug, Default, Clone, Deserialize)]
#[serde(default)]
pub struct Dump {
    pub path: String,
    pub version: String,
    pub problem: String,
}

#[derive(Debug, Default, Clone, Deserialize)]
#[serde(default)]
pub struct Data {
    pub ready: bool,
    pub region: String,
    pub gemballa: bool,
    pub built: String,
    pub adopted: bool,
    pub kept: bool,
    /// what the data step has to do: full, old (made by other tools), quick or none; work_kept: the same when old data is kept
    pub work: String,
    pub work_kept: String,
    pub sources: bool,
}

#[derive(Debug, Default, Clone, Deserialize)]
#[serde(default)]
pub struct Earlier {
    pub path: String,
    pub problem: String,
    pub found: bool,
    pub region: String,
    pub gemballa: bool,
    pub size: u64,
    pub built: Option<String>,
    pub comes: Vec<String>,
}

#[derive(Debug, Default, Clone, Deserialize)]
#[serde(default)]
pub struct Tool {
    pub name: String,
    pub state: String,
    pub note: String,
    pub cmd: String,
}

#[derive(Debug, PartialEq)]
pub enum Event {
    Log(String),
    Step { cur: usize, total: usize, msg: String },
    Bar { frac: f32, left: i64, label: String },
    Fail { text: String, log: String },
    Done(i32),
}

/// one line of setup.py's output; the [FURA_...] ones are for this app
pub fn parse(line: &str) -> Event {
    parse_marker(line).unwrap_or_else(|| Event::Log(line.to_string()))
}

fn parse_marker(line: &str) -> Option<Event> {
    let (kind, rest) = line.strip_prefix("[FURA_")?.split_once(' ')?;
    if kind == "FAIL]" {
        let v: serde_json::Value = serde_json::from_str(rest).ok()?;
        let get = |k: &str| v[k].as_str().unwrap_or("").to_string();
        return Some(Event::Fail { text: get("text"), log: get("log") });
    }
    let (head, msg) = rest.split_once(']')?;
    let msg = msg.trim().to_string();
    match kind {
        "STEP" => {
            let (a, b) = head.split_once('/')?;
            Some(Event::Step { cur: a.parse().ok()?, total: b.parse::<usize>().ok()?.max(1), msg })
        }
        "BAR" => {
            let (a, b) = head.split_once(' ')?;
            Some(Event::Bar { frac: a.parse::<f32>().ok()?.clamp(0.0, 1.0), left: b.parse().ok()?, label: msg })
        }
        _ => None,
    }
}

pub fn find_repo_root() -> Option<PathBuf> {
    let exe = std::env::current_exe().ok().and_then(|e| e.parent().map(Path::to_path_buf));
    for start in [std::env::current_dir().ok(), exe].into_iter().flatten() {
        if let Some(d) = start.ancestors().take(9).find(|d| d.join("setup.py").is_file() && d.join("build.py").is_file()) {
            return Some(d.to_path_buf());
        }
    }
    None
}

fn quiet(cmd: &mut Command) -> &mut Command {
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        cmd.creation_flags(0x0800_0000); // (no console window)
    }
    cmd
}

/// the setup's own Python once it exists, else the computer's (3.9 or newer)
pub fn find_python(root: &Path) -> Option<String> {
    for c in ["Scripts/python.exe", "bin/python3", "bin/python"] {
        let p = root.join(".super3dx/venv").join(c);
        if p.is_file() {
            return Some(p.to_string_lossy().into_owned());
        }
    }
    let names: &[&str] = if cfg!(windows) { &["python", "python3", "py"] } else { &["python3", "python"] };
    let test = "import sys; sys.exit(sys.version_info < (3, 9))";
    names.iter().find(|n| python(n).args(["-c", test]).stdout(Stdio::null()).stderr(Stdio::null()).status().is_ok_and(|s| s.success())).map(|n| n.to_string())
}

fn python(bin: &str) -> Command {
    let mut cmd = Command::new(bin);
    quiet(&mut cmd).stdin(Stdio::null());
    if cfg!(target_os = "macos") {
        // (an app started from the Finder does not have Homebrew's folders)
        let path = std::env::var("PATH").unwrap_or_default();
        cmd.env("PATH", format!("{path}:/opt/homebrew/bin:/usr/local/bin"));
    }
    cmd
}

fn setup(py: &str, root: &Path, args: &[String]) -> Command {
    let mut cmd = python(py);
    cmd.arg(root.join("setup.py")).args(args).current_dir(root).env("FURA_GUI", "1").env("PYTHONUNBUFFERED", "1").env("PYTHONUTF8", "1");
    cmd.stdout(Stdio::piped()).stderr(Stdio::piped());
    cmd
}

/// a newer release on GitHub (setup.py --mode update --check); no version: there is none, or no connection
#[derive(Debug, Default, Clone, Deserialize)]
#[serde(default)]
pub struct Release {
    pub version: String,
    pub page: String,
    pub git: bool,
}

pub fn ask_release(py: String, root: PathBuf, tx: Sender<Release>, ctx: egui::Context) {
    thread::spawn(move || {
        let Ok(o) = setup(&py, &root, &["--mode", "update", "--check"].map(String::from)).output() else { return };
        let out = String::from_utf8_lossy(&o.stdout);
        if let Some(r) = out.lines().rev().find(|l| l.starts_with('{')).and_then(|l| serde_json::from_str(l).ok()) {
            let _ = tx.send(r);
            ctx.request_repaint();
        }
    });
}

/// starts the app that an update has put into the setup's folder
pub fn restart(root: &Path) -> bool {
    let name = if cfg!(windows) { "setup-gui.exe" } else if cfg!(target_os = "macos") { "setup-gui-macos" } else { "setup-gui-linux" };
    Command::new(root.join(name)).current_dir(root).spawn().is_ok()
}

/// the version of the setup in `root`: this program stays the same when only the version changes (tools/test/check_app.py)
pub fn version(root: &Path) -> String {
    let s = std::fs::read_to_string(root.join("tools/setup_gui/Cargo.toml")).unwrap_or_default();
    s.lines().find_map(|l| l.strip_prefix("version = ")).unwrap_or("").trim().trim_matches('"').into()
}

/// setup.py --mode status, on its own thread; the answer goes to `tx` with its number
pub fn ask_status(py: String, root: PathBuf, args: Vec<String>, n: u64, tx: Sender<(u64, Result<Status, String>)>, ctx: egui::Context) {
    thread::spawn(move || {
        let r = match setup(&py, &root, &args).output() {
            Ok(o) => {
                let out = String::from_utf8_lossy(&o.stdout);
                match out.lines().rev().find(|l| l.starts_with('{')) {
                    Some(l) => serde_json::from_str(l).map_err(|e| e.to_string()),
                    None => Err(format!("{out}{}", String::from_utf8_lossy(&o.stderr)).trim().to_string()),
                }
            }
            Err(e) => Err(e.to_string()),
        };
        let _ = tx.send((n, r));
        ctx.request_repaint();
    });
}

/// a running setup.py and everything it started
pub struct Job {
    pid: u32,
}

impl Job {
    /// asks the whole group to stop (Python then tidies up after itself), and ends what is left after a moment
    pub fn stop(&self) {
        let pid = self.pid;
        if cfg!(windows) {
            let _ = quiet(&mut Command::new("taskkill")).args(["/T", "/F", "/PID", &pid.to_string()]).status();
            return;
        }
        let kill = move |sig: &str| {
            let _ = Command::new("kill").args([sig, "--", &format!("-{pid}")]).stdout(Stdio::null()).stderr(Stdio::null()).status();
        };
        kill("-INT");
        let end = move || {
            thread::sleep(std::time::Duration::from_secs(3));
            kill("-KILL");
        };
        // (its own process group, so nothing else can have this number while one of its programs lives)
        thread::spawn(end);
    }
}

fn read_lines(from: impl Read, tx: &Sender<Event>, ctx: &egui::Context) {
    let mut r = BufReader::new(from);
    let mut buf = Vec::new();
    while r.read_until(b'\n', &mut buf).is_ok_and(|n| n > 0) {
        // (a compiler or tar may write in another encoding, and a download's bar comes back with \r)
        let text = String::from_utf8_lossy(&buf);
        let line = text.trim_end().rsplit('\r').next().unwrap_or("");
        let _ = tx.send(parse(line));
        ctx.request_repaint();
        buf.clear();
    }
}

pub fn start(py: &str, root: &Path, args: &[String], tx: Sender<Event>, ctx: egui::Context) -> Result<Job, String> {
    let mut cmd = setup(py, root, args);
    #[cfg(unix)]
    {
        use std::os::unix::process::CommandExt;
        cmd.process_group(0);
    }
    let mut child = cmd.spawn().map_err(|e| format!("Python could not be started: {e}"))?;
    let job = Job { pid: child.id() };
    let (out, err) = (child.stdout.take().unwrap(), child.stderr.take().unwrap());
    let (tx2, ctx2) = (tx.clone(), ctx.clone());
    let e = thread::spawn(move || read_lines(err, &tx2, &ctx2));
    thread::spawn(move || {
        read_lines(out, &tx, &ctx);
        let _ = e.join();
        let code = child.wait().ok().and_then(|s| s.code()).unwrap_or(-1);
        let _ = tx.send(Event::Done(code));
        ctx.request_repaint();
    });
    Ok(job)
}

pub fn open(path: &Path) {
    let opener = if cfg!(windows) { "explorer" } else if cfg!(target_os = "macos") { "open" } else { "xdg-open" };
    let _ = Command::new(opener).arg(path).spawn();
}

/// starts the game built for this computer
pub fn play(root: &Path, lite: bool) -> Result<(), String> {
    let host = if cfg!(windows) { "windows" } else if cfg!(target_os = "macos") { "macos" } else { "linux" };
    let dir = root.join("output").join(if lite { "lite" } else { "" }).join(host);
    let mut cmd = if cfg!(windows) {
        let mut c = Command::new("cmd");
        c.arg("/C").arg(dir.join("play.bat"));
        c
    } else {
        Command::new(dir.join(if host == "macos" { "play.command" } else { "play.sh" }))
    };
    quiet(&mut cmd).current_dir(&dir).stdin(Stdio::null()).stdout(Stdio::null()).stderr(Stdio::null()).spawn().map(|_| ()).map_err(|e| e.to_string())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn markers() {
        assert_eq!(parse("[FURA_STEP 2/3] Building"), Event::Step { cur: 2, total: 3, msg: "Building".into() });
        assert_eq!(parse("[FURA_BAR 0.5000 -1] 3 of 6 files"), Event::Bar { frac: 0.5, left: -1, label: "3 of 6 files".into() });
        assert_eq!(parse("[FURA_BAR 7 61] x"), Event::Bar { frac: 1.0, left: 61, label: "x".into() });
        assert_eq!(parse(r#"[FURA_FAIL] {"step": "bgm", "text": "a\nb", "log": "/l"}"#), Event::Fail { text: "a\nb".into(), log: "/l".into() });
        for odd in ["[FURA_BAR x y] z", "[FURA_STEP 1]", "[FURA_FAIL] {", "[FURA_", "plain", ""] {
            assert_eq!(parse(odd), Event::Log(odd.into()));
        }
    }

    #[cfg(unix)]
    #[test]
    fn stop_ends_the_whole_group() {
        let d = std::env::temp_dir().join(format!("fura-setup-test-{}", std::process::id()));
        std::fs::create_dir_all(&d).unwrap();
        // (a child that does not care about INT, as some build tools)
        std::fs::write(d.join("setup.py"), "import subprocess\np = subprocess.Popen(['sh', '-c', 'trap \"\" INT; sleep 60; sleep 60'])\nprint('child', p.pid, flush=True)\np.wait()\n").unwrap();
        let (tx, rx) = std::sync::mpsc::channel();
        let job = start("python3", &d, &[], tx, egui::Context::default()).unwrap();
        let Event::Log(l) = rx.recv().unwrap() else { panic!() };
        let pid = l.strip_prefix("child ").unwrap().to_string();
        assert!(Path::new("/proc").join(&pid).exists() || !Path::new("/proc/self").exists());
        job.stop();
        while !matches!(rx.recv_timeout(std::time::Duration::from_secs(20)).unwrap(), Event::Done(_)) {}
        assert!(!Command::new("kill").args(["-0", &pid]).stderr(Stdio::null()).status().unwrap().success());
        let _ = std::fs::remove_dir_all(&d);
    }
}
