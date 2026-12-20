//! `f3dlc`: the Fura DLC Kit command line.

use std::path::{Path, PathBuf};
use std::process::{Command, ExitCode};

const USAGE: &str = "\
f3dlc - Fura DLC Kit

  f3dlc new <map|track|course|bgm> <id> [dir]   a pack folder with a starter manifest.json
  f3dlc validate <dir|pack.F3DLC>               check a pack
  f3dlc pack <dir> [-o pack.F3DLC]              validate, then zip
  f3dlc unpack <pack.F3DLC> <dir>
  f3dlc wpk info <file.wpk>
  f3dlc build map <in.glb|obj> <out.F3DLC> ...  runs tools/pack_custom_map.py (Python, numpy, Pillow)
  f3dlc build course ... <out.F3DLC>            runs tools/pack_custom_course.py
";

type Res = Result<(), String>;

fn err(e: impl std::fmt::Display) -> String {
    e.to_string()
}

fn check(path: &Path) -> Res {
    let issues = dlc_kit::validate(path).map_err(err)?;
    issues.iter().for_each(|i| println!("{i}"));
    if dlc_kit::has_errors(&issues) {
        return Err(format!("{} does not pass", path.display()));
    }
    println!("{}: OK", path.display());
    Ok(())
}

/// `tools/`, from `F3DLC_TOOLS`, or above the current folder or this program.
fn tools_dir() -> Option<PathBuf> {
    if let Some(d) = std::env::var_os("F3DLC_TOOLS") {
        return Some(d.into());
    }
    let starts = [std::env::current_dir().ok(), std::env::current_exe().ok()];
    starts.iter().flatten().flat_map(|s| s.ancestors()).map(|a| a.join("tools")).find(|t| t.join("pack_custom_map.py").is_file())
}

fn build(kind: &str, args: &[String]) -> Res {
    let script = match kind {
        "map" => "pack_custom_map.py",
        "course" => "pack_custom_course.py",
        _ => return Err("build: map or course".into()),
    };
    let tools = tools_dir().ok_or("cannot find the game's tools/ folder; set F3DLC_TOOLS")?;
    let venv = tools.join("../.super3dx/venv/bin/python");
    let python = if venv.is_file() { venv } else if cfg!(windows) { "python".into() } else { "python3".into() };
    let status = Command::new(&python)
        .arg(tools.join(script))
        .args(args)
        .status()
        .map_err(|e| format!("cannot run {}: {e}. Building from a mesh needs Python 3 with numpy and Pillow", python.display()))?;
    if status.success() {
        Ok(())
    } else {
        Err(format!("{script} failed"))
    }
}

fn run(args: &[String]) -> Res {
    let a: Vec<&str> = args.iter().map(String::as_str).collect();
    match a.as_slice() {
        ["new", kind, id, rest @ ..] if rest.len() <= 1 => {
            let m = dlc_kit::starter(kind, id).ok_or("new: map, track, course or bgm")?;
            let dir = Path::new(rest.first().copied().unwrap_or(id));
            let path = dir.join("manifest.json");
            if path.exists() {
                return Err(format!("{} already exists", path.display()));
            }
            std::fs::create_dir_all(dir).map_err(err)?;
            std::fs::write(&path, serde_json::to_string_pretty(&m).map_err(err)? + "\n").map_err(err)?;
            println!("wrote {}", path.display());
            Ok(())
        }
        ["validate", path] => check(Path::new(path)),
        ["pack", dir, rest @ ..] => {
            let dir = Path::new(dir);
            let out = match rest {
                [] => {
                    let name = dir.canonicalize().map_err(err)?.file_name().ok_or("no folder name")?.to_string_lossy().into_owned();
                    PathBuf::from(format!("{name}.F3DLC"))
                }
                ["-o", out] => PathBuf::from(out),
                _ => return Err(USAGE.into()),
            };
            check(dir)?;
            dlc_kit::pack(&dlc_kit::pack_root(dir), &out).map_err(err)?;
            println!("wrote {}", out.display());
            Ok(())
        }
        ["unpack", pack, dir] => dlc_kit::unpack(Path::new(pack), Path::new(dir)).map_err(err),
        ["wpk", "info", file] => {
            let i = dlc_kit::read_wpk(&std::fs::read(file).map_err(err)?)?;
            println!("{}: {} textures, {} chunks, {} batches, {} vertices, {} triangles", i.magic, i.textures.len(), i.chunks, i.batches, i.vertices, i.triangles);
            if let Some((lo, hi)) = i.bounds {
                println!("bounds (m): {lo:.1?} .. {hi:.1?}");
            }
            i.textures.iter().for_each(|(n, w, h)| println!("  {w}x{h} {n}"));
            Ok(())
        }
        ["build", kind, ..] => build(kind, &args[2..]),
        _ => Err(USAGE.into()),
    }
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    match run(&args) {
        Ok(()) => ExitCode::SUCCESS,
        Err(e) => {
            eprintln!("{e}");
            ExitCode::FAILURE
        }
    }
}
