// A worker: copies the player's own game data (the data zip, or the data folder) into the browser's private storage, data/ there.
// Every file done is written to import.log, so an import that was cut short goes on where it stopped; data.ok is written last.
const SKIP = /\.(wmv|mp4|m4a)$|(^|\/)(save|captures|exports)\/|(^|\/)(log.*\.txt|\.[^/]*)$/i; // videos are not played, .m4a are twins of the .ogg
let need = 0;
const say = (kind, o) => postMessage({ kind, ...o });

const T = new Uint32Array(256).map((_, n) => { for (let k = 0; k < 8; ++k) n = n & 1 ? 0xedb88320 ^ (n >>> 1) : n >>> 1; return n; });
const crc = (c, b) => { for (let i = 0; i < b.length; ++i) c = T[(c ^ b[i]) & 255] ^ (c >>> 8); return c; };

/** The host's data zip as a blob, as far as this file needs one: read by pieces of 8 MB, the next one asked for ahead. */
function far(url, size) {
  const P = 8 << 20, got = new Map(), rest = ms => new Promise(r => setTimeout(r, ms));
  const load = async k => {
    for (let n = 1; ; ++n) {
      try {
        const r = await fetch(url, { headers: { Range: `bytes=${k * P}-${Math.min((k + 1) * P, size) - 1}` }, cache: "no-store", signal: AbortSignal.timeout(120000) });
        const b = r.status === 206 ? new Uint8Array(await r.arrayBuffer()) : null;
        if (b?.length === Math.min(P, size - k * P)) return b;
        if (r.status === 404 || r.status === 416 || b) n = 5; // (not a passing thing: another file, or none)
      } catch { }
      if (n >= 5) throw Error("The download stopped: the host does not answer. What came is kept: press Download to go on.");
      await rest(n * 1000);
    }
  };
  const piece = k => {
    if (!got.has(k)) {
      const p = load(k);
      p.catch(() => got.delete(k)), got.set(k, p); // (whoever waits for it hears of it; asked ahead, nobody may)
      if (got.size > 4) got.delete(got.keys().next().value);
    }
    return got.get(k);
  };
  const part = (a, b) => ({ size: b - a, slice: (x, y = b - a) => part(Math.min(a + x, b), Math.min(a + y, b)), arrayBuffer: async () => {
    const out = new Uint8Array(b - a);
    for (let at = a; at < b;) {
      const k = Math.floor(at / P), from = piece(k);
      if ((k + 1) * P < size) piece(k + 1);
      const s = (await from).subarray(at - k * P, Math.min(b - k * P, P));
      out.set(s, at - a), at += s.length;
    }
    return out.buffer;
  } });
  return part(0, size);
}

/** A blob's bytes, 4 MB at a time. */
async function* pieces(blob) {
  for (let a = 0; a < blob.size; a += 4 << 20) yield new Uint8Array(await blob.slice(a, a + (4 << 20)).arrayBuffer());
}
async function* inflated(blob) {
  const z = new DecompressionStream("deflate-raw"), to = z.writable.getWriter(), from = z.readable.getReader();
  const feed = (async () => { for await (const b of pieces(blob)) await to.write(b); await to.close(); })();
  feed.catch(() => {}); // (damaged data: the reader below says so)
  for (let r; !(r = await from.read()).done;) yield r.value;
  await feed;
}

/** The zip's files: [{name, size, open(), crc}] from its central directory. */
async function zipFiles(file) {
  const view = async (a, n) => new DataView(await file.slice(a, a + n).arrayBuffer());
  const tailAt = Math.max(0, file.size - 65557), tail = await view(tailAt, 65557);
  let e = tail.byteLength - 22;
  while (e >= 0 && tail.getUint32(e, true) !== 0x06054b50) --e;
  if (e < 0) throw Error("This is not a zip file, or it is cut short.");
  const count = tail.getUint16(e + 10, true), dirSize = tail.getUint32(e + 12, true), dirAt = tail.getUint32(e + 16, true);
  if (count === 0xffff || dirAt === 0xffffffff) throw Error("This zip is too big a kind (zip64). Unpack it and pick the folder.");
  const d = await view(dirAt, dirSize), out = [];
  for (let p = 0, i = 0; i < count; ++i) {
    if (p + 46 > d.byteLength || d.getUint32(p, true) !== 0x02014b50) throw Error("The zip's list of files is damaged.");
    const method = d.getUint16(p + 10, true), want = d.getUint32(p + 16, true), packed = d.getUint32(p + 20, true), size = d.getUint32(p + 24, true);
    const nl = d.getUint16(p + 28, true), xl = d.getUint16(p + 30, true), cl = d.getUint16(p + 32, true), at = d.getUint32(p + 42, true);
    const name = new TextDecoder().decode(new Uint8Array(d.buffer, p + 46, nl));
    p += 46 + nl + xl + cl;
    if (name.endsWith("/")) continue;
    if (method !== 0 && method !== 8) throw Error(`${name}: packed in a way this page cannot read.`);
    out.push({ name, size, crc: want, open: async () => {
      const h = await view(at, 30);
      if (h.byteLength < 30 || h.getUint32(0, true) !== 0x04034b50) throw Error(`${name}: the zip is damaged here.`);
      const from = at + 30 + h.getUint16(26, true) + h.getUint16(28, true), s = file.slice(from, from + packed);
      return method ? inflated(s) : pieces(s);
    } });
  }
  return out;
}

const folderFiles = files => files.map(({ file, path }) => ({ name: path, size: file.size, time: file.lastModified, open: async () => pieces(file) }));

async function run({ zip, files, url, size, phys }) {
  if (url) zip = far(url, size);
  let list = zip ? await zipFiles(zip) : folderFiles(files);
  const img = list.filter(f => /(^|\/)phys\.img$/.test(f.name)).sort((a, b) => a.name.length - b.name.length)[0];
  if (!img) throw Error("No game data in there: phys.img is missing. Pick the data folder made by the Fura3DXPlus Setup, or its zip.");
  const root = img.name.slice(0, -"phys.img".length);
  list = list.filter(f => f.name.startsWith(root)).map(f => ({ ...f, path: f.name.slice(root.length) })).filter(f => !SKIP.test(f.path));
  for (const f of list) if (/\\|(^|\/)\.\.?(\/|$)|^\//.test(f.path)) throw Error(`Unsafe file name in there: ${f.path}`);
  if (!list.some(f => f.path === "menu.bin")) throw Error("The game data is not complete: menu.bin is missing.");

  const parts = [];
  for await (const b of await img.open()) parts.push(b);
  const hash = new Uint8Array(await crypto.subtle.digest("SHA-256", await new Blob(parts).arrayBuffer()));
  const got = [...hash].map(b => b.toString(16).padStart(2, "0")).join("");
  if (got !== phys) throw Error("This data was made from another copy or region of the game than this program, so they do not fit together. " +
    `(phys.img ${got.slice(0, 8)}, wanted ${phys.slice(0, 8)})`);

  const top = await navigator.storage.getDirectory(), data = await top.getDirectoryHandle("data", { create: true });
  await top.removeEntry("data.ok").catch(() => {});
  const key = f => `${f.path}|${f.size}|${f.crc ?? f.time}`;
  const log = await (await top.getFileHandle("import.log", { create: true })).createSyncAccessHandle();
  try {
    const old = new Uint8Array(log.getSize());
    log.read(old, { at: 0 });
    const done = new Map(new TextDecoder().decode(old).split("\n").map(l => [l.split("|")[0], l])); // (a file imported twice: its last line)
    let logAt = old.length;
    const total = list.reduce((n, f) => n + f.size, 0);
    let bytes = 0;
    const dirs = new Map();
    const dirOf = async parts => {
      let dir = data, at = "";
      for (const p of parts) at += p + "/", dir = dirs.get(at) ?? dirs.set(at, await dir.getDirectoryHandle(p, { create: true })).get(at);
      return dir;
    };
    const kept = async f => { // (the computer went off before it reached the disk: another size)
      const parts = f.path.split("/"), name = parts.pop();
      try { return done.get(f.path) === key(f) && (await (await (await dirOf(parts)).getFileHandle(name)).getFile()).size === f.size; } catch { return false; }
    };
    const todo = [];
    for (const f of list) if (await kept(f)) bytes += f.size; else todo.push(f);
    // (navigator.storage.estimate() is no use for a check first: Brave always says 2 GB and lets more be written)
    need = total - bytes;
    say("progress", { bytes, total });
    let told = 0;
    const note = l => { logAt += log.write(new TextEncoder().encode(l + "\n"), { at: logAt }); };
    const one = async f => {
      const parts = f.path.split("/"), name = parts.pop();
      const out = await (await (await dirOf(parts)).getFileHandle(name, { create: true })).createSyncAccessHandle();
      try {
        if (done.has(f.path)) note(f.path + "|"); // (its old line is no longer true, should this stop halfway)
        out.truncate(0);
        let at = 0, c = 0xffffffff;
        for await (const b of await f.open()) {
          if (f.crc !== undefined) c = crc(c, b);
          if (out.write(b, { at }) !== b.length) throw new DOMException("", "QuotaExceededError");
          at += b.length, bytes += b.length;
          if (performance.now() - told > 100) told = performance.now(), say("progress", { bytes, total, name: f.path });
        }
        if (at !== f.size || (f.crc !== undefined && (c ^ 0xffffffff) >>> 0 !== f.crc)) throw Error(`${f.path} is damaged in the file you picked.`);
        if (at > 1 << 20) out.flush(); // (not the small ones: 1800 forced writes made the disk stop for up to a minute. A resume looks at their sizes)
      } finally { out.close(); }
      note(key(f));
    };
    for (const f of todo) await one(f).catch(e => { throw e.name === "TypeError" ? Error(`${f.path} is damaged in the file you picked.`) : e; });
    log.flush();
    const ok = await (await top.getFileHandle("data.ok", { create: true })).createSyncAccessHandle();
    ok.truncate(0), ok.write(new TextEncoder().encode(JSON.stringify({ phys: got, files: list.length, bytes: total })), { at: 0 }), ok.flush(), ok.close();
    say("done", { files: list.length, bytes: total });
  } finally { log.close(); }
}
onmessage = e => run(e.data).catch(err => say("error", { text: err.name === "QuotaExceededError" ? `Not enough room for the game's ${(need / 1e9).toFixed(1)} GB in this browser's storage. What was copied is kept: make room and pick the data again.` : err.message }));
