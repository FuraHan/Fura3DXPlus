//! `f3dlc`: the Fura DLC Kit command line.

use std::path::{Path, PathBuf};
use std::process::ExitCode;

const USAGE: &str = "\
f3dlc - Fura DLC Kit

  f3dlc new <map|track|course|bgm> <id> [dir]   a pack folder with a starter manifest.json
  f3dlc validate <dir|pack.F3DLC>               check a pack
  f3dlc pack <dir> [-o pack.F3DLC]              validate, then zip
  f3dlc unpack <pack.F3DLC> <dir>
  f3dlc wpk info <file.wpk>
  f3dlc import <in.glb|obj> <pack dir> [--chunk 200] [--cell 40]
                                                map.wpk, map.wcl and minimap.png from a mesh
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

fn import(input: &str, dir: &str, opts: &[&str]) -> Res {
    let (mut chunk, mut cell) = (200.0f32, 40.0f64);
    for o in opts.chunks(2) {
        match o {
            ["--chunk", v] => chunk = v.parse().map_err(err)?,
            ["--cell", v] => cell = v.parse().map_err(err)?,
            _ => return Err(USAGE.into()),
        }
    }
    let dir = dlc_kit::pack_root(Path::new(dir));
    let mut m = dlc_kit::load_manifest(&dir)?;
    println!("{}", dlc_kit::mesh::import(&dir, Path::new(input), &mut m, chunk, cell)?);
    std::fs::write(dir.join("manifest.json"), format!("{m:#}\n")).map_err(err)?;
    check(&dir)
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
        ["import", input, dir, opts @ ..] => import(input, dir, opts),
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
