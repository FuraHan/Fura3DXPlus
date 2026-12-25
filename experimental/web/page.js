// The page: first the game data (import.js), then the game (game.js, built by the Makefile) with its keys, mouse, touches, pads and sound.
// Test hooks in the address, as docs/TESTING.md's variables: ?MT3DX_SCRIPT=37:@OK&WEB_STATS=1&play
const $ = id => document.getElementById(id);
const Q = new URLSearchParams(location.search);
const show = id => { for (const s of ["need", "busy", "ready"]) $(s).hidden = s !== id; };
const fail = t => { $("error").textContent = t; $("error").hidden = !t; };
const gb = n => (n / 1e9).toFixed(2) + " GB";
const log = [];
const note = t => { log.push(t); if (log.length > 2000) log.shift(); };
let build, M, host = { data: 0 }; // host.json: the size of the game data this host hands out (serve.py --data), 0: none

const top_ = () => navigator.storage.getDirectory();
async function readJson(name) {
  try { return JSON.parse(await (await (await (await top_()).getFileHandle(name)).getFile()).text()); } catch { return null; }
}
async function fileAt(path) { // a path of the game's (/opfs/save/...), as a file handle
  const parts = path.replace(/^\/opfs\//, "").split("/"), name = parts.pop();
  let d = await top_();
  for (const p of parts) d = await d.getDirectoryHandle(p, { create: true });
  return d.getFileHandle(name, { create: true });
}

async function home() {
  const ok = await readJson("data.ok");
  if (ok && ok.phys === build.phys) {
    $("kept").textContent = `Game data on this device: ${gb(ok.bytes)}.`;
    show("ready"), warm();
    if (Q.has("play")) play(); else $("play").focus();
  } else {
    if (ok) fail("The game was updated and needs its data again (made by the same version).");
    $("offer").hidden = !host.data, $("download").textContent = `Download the game data (${gb(host.data)})`, $("zip").className = host.data ? "second" : "";
    show("need");
  }
}

function start(what) {
  fail(""), show("busy");
  navigator.storage.persist?.(); // (asks the browser not to clear it when the disk runs low)
  const w = new Worker("import.js");
  const end = () => { w.terminate(); removeEventListener("beforeunload", stay); };
  const stay = e => e.preventDefault();
  addEventListener("beforeunload", stay);
  w.onmessage = ({ data: m }) => {
    if (m.kind === "progress") $("bar").value = m.bytes / m.total, $("detail").textContent = `${gb(m.bytes)} of ${gb(m.total)}${m.name ? " · " + m.name : ""}`;
    if (m.kind === "done") end(), home();
    if (m.kind === "error") end(), fail(m.text), show("need");
  };
  w.onerror = e => { end(), fail(e.message || "The copy stopped."), show("need"); };
  w.postMessage({ ...what, phys: build.phys });
}

// ---- the game ----
const Page = globalThis.Page = {
  started() { $("front").hidden = true; $("canvas").focus(); document.title = "Fura3DXPlus"; },
  over(why) {
    if (why === "import") return location.reload(); // (SAVE DATA's import: the save is put in at the next start)
    if (why === "exit") return location.assign(location.pathname);
    const T = { storage: "This browser gives no private storage (a private window?).", webgl: "This browser or graphics card has no WebGL 2.", init: "The game could not start.", crash: "The game stopped." };
    fail(`${T[why] || why}\n\n${log.slice(-6).join("\n")}`), $("front").hidden = false, $("busy").hidden = true, $("ready").hidden = true;
  },
  async give(path) { // a file the game made (an exported save, a photo): the browser's download
    const f = await (await fileAt(path)).getFile(), a = document.createElement("a");
    a.href = URL.createObjectURL(f), a.download = path.split("/").pop(), a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 60000);
  },
  pick(dir) { // a file for the game (a save to import), into dir
    const i = $("savefile");
    i.value = "";
    i.onchange = async () => {
      const f = i.files[0], out = await (await fileAt(`${dir}/${f.name}`)).createWritable();
      await out.write(f), await out.close();
      M.ccall("web_picked", null, ["string"], [f.name]);
    };
    i.oncancel = () => M.ccall("web_picked", null, ["string"], [""]);
    if (navigator.userActivation?.isActive !== false) i.click(); else addEventListener("pointerup", () => i.click(), { once: true }); // (a pad's button may not open it: the next click does)
  },
};

const refresh = () => new Promise(done => { // the screen's refresh rate: the middle of 40 frames
  const t = [];
  const f = now => { t.push(now); if (t.length < 41) return requestAnimationFrame(f); const d = t.slice(1).map((x, i) => x - t[i]).sort((a, b) => a - b); done(1000 / d[20]); };
  requestAnimationFrame(f);
});

// what needs no click is done while the page waits for one: the screen measured, the program fetched and compiled
let ready;
const warm = () => ready ??= Promise.all([refresh(), WebAssembly.compileStreaming(fetch("game.wasm")),
  new Promise((ok, no) => { const s = document.createElement("script"); s.src = "game.js", s.onload = ok, s.onerror = () => no(Error("game.js did not load")), document.head.append(s); })]);

async function play() {
  const touch = matchMedia("(pointer: coarse)").matches && !matchMedia("(any-pointer: fine)").matches;
  if (touch) document.documentElement.requestFullscreen?.().then(() => screen.orientation.lock("landscape")).catch(() => {}); // (first: it must be in the tap itself)
  const awake = () => document.hidden || navigator.wakeLock?.request("screen").catch(() => {}); // (a pad's player never touches the screen; a hidden page loses the lock)
  awake(), document.addEventListener("visibilitychange", awake);
  show("busy"), $("what").textContent = "Starting…", $("bar").removeAttribute("value"), $("detail").textContent = "";
  const sound = new AudioContext({ sampleRate: 44100, latencyHint: "interactive" }); // (made in the click, so it may play)
  let hz, program;
  try { [hz, program] = await warm(); } catch (e) { return ready = null, fail(`The game could not be loaded: ${e.message}`), show("ready"); }
  const env = { WEB_HZ: String(hz) };
  if (touch) env.WEB_TOUCH = "1";
  for (const [k, v] of Q) if (/^(MT3DX|WMMT|WEB)_/.test(k)) env[k] = v;
  const out = t => { note(t), console.log(t); };
  M = globalThis.Game = await createGame({ canvas: $("canvas"), instantiateWasm: (imports, done) => (WebAssembly.instantiate(program, imports).then(i => done(i, program)), {}), print: out, printErr: out, preRun: m => Object.assign(m.ENV, env), onAbort: why => { note(String(why)), Page.over("crash"); } });
  addEventListener("error", e => note(e.message));
  size(), input();
  await sound.audioWorklet.addModule("audio.js");
  const node = new AudioWorkletNode(sound, "ring", { numberOfInputs: 0, outputChannelCount: [2],
    processorOptions: { memory: M.HEAP8.buffer, ring: M._web_ring(0), head: M._web_ring(1), tail: M._web_ring(2), size: 8192 } });
  node.connect(sound.destination);
  globalThis.Sound = sound;
  const wake = () => { if (!document.hidden) sound.resume(); };
  for (const e of ["pointerdown", "keydown"]) addEventListener(e, wake);
  document.addEventListener("visibilitychange", () => document.hidden ? sound.suspend() : wake());
}

const scale = () => Math.min(devicePixelRatio || 1, 2); // shortcut: at most 2 device pixels a CSS pixel, make it an option if a 3x phone looks soft
function size() { // the canvas: the whole page, or a 4:3 in the middle of one taller than that (the game has nothing to show above it)
  const c = $("canvas"), h = Math.min(innerHeight, Math.floor(innerWidth * 3 / 4));
  c.style.height = h + "px", c.style.top = Math.floor((innerHeight - h) / 2) + "px";
  M._web_size(Math.round(innerWidth * scale()), Math.round(h * scale()));
}

// a key as SDL's keycode (src/bind.c keeps those in its file)
const KEYS = { ArrowRight: 0x4f, ArrowLeft: 0x50, ArrowDown: 0x51, ArrowUp: 0x52, Insert: 0x49, Home: 0x4a, PageUp: 0x4b, End: 0x4d, PageDown: 0x4e,
  NumpadDivide: 0x54, NumpadMultiply: 0x55, NumpadSubtract: 0x56, NumpadAdd: 0x57, NumpadEnter: 0x58, Numpad0: 0x62, NumpadDecimal: 0x63,
  ControlLeft: 0xe0, ShiftLeft: 0xe1, AltLeft: 0xe2, MetaLeft: 0xe3, ControlRight: 0xe4, ShiftRight: 0xe5, AltRight: 0xe6, MetaRight: 0xe7 };
for (let i = 1; i <= 9; ++i) KEYS["Numpad" + i] = 0x58 + i;
for (let i = 1; i <= 12; ++i) KEYS["F" + i] = 0x39 + i;
const PLAIN = { Enter: 13, Escape: 27, Backspace: 8, Tab: 9, Space: 32, Delete: 127, Minus: 45, Equal: 61, BracketLeft: 91, BracketRight: 93 };
function keyCode(e) {
  if (KEYS[e.code]) return 0x40000000 | KEYS[e.code];
  if (PLAIN[e.code]) return PLAIN[e.code];
  if (/^Digit\d$/.test(e.code)) return e.code.charCodeAt(5);
  const k = e.key.toLowerCase();
  return k.length === 1 && k.charCodeAt(0) < 128 ? k.charCodeAt(0) : /^Key[A-Z]$/.test(e.code) ? e.code.toLowerCase().charCodeAt(3) : 0;
}

function input() {
  const c = $("canvas"), at = e => [e.clientX * scale(), (e.clientY - c.offsetTop) * scale()];
  addEventListener("resize", size);
  const held = new Set();
  addEventListener("keydown", e => {
    const k = keyCode(e);
    if (!k || e.code === "F11" || e.code === "F12" || e.metaKey || e.ctrlKey && e.code !== "ControlLeft" && e.code !== "ControlRight") return; // (the browser's own)
    e.preventDefault(), held.add(k), M._web_key(k, 1 | (e.repeat ? 2 : 0) | (e.altKey || e.ctrlKey ? 4 : 0));
  });
  addEventListener("keyup", e => { const k = keyCode(e); if (held.delete(k)) M._web_key(k, 0); });
  addEventListener("blur", () => { for (const k of held) M._web_key(k, 0); held.clear(); }); // (a key let go elsewhere would stay down)

  const fingers = new Map(); // pointerId -> the game's finger
  const BEGAN = 0, MOVED = 1, ENDED = 2;
  c.addEventListener("pointerdown", e => {
    c.focus(), c.setPointerCapture(e.pointerId);
    if (e.pointerType === "mouse" && e.button === 2) return M._web_right(BEGAN, ...at(e));
    if (e.button !== 0) return;
    let f = 0;
    while ([...fingers.values()].includes(f)) ++f;
    fingers.set(e.pointerId, f), M._web_touch(f, BEGAN, ...at(e));
  });
  c.addEventListener("pointermove", e => {
    if (fingers.has(e.pointerId)) M._web_touch(fingers.get(e.pointerId), MOVED, ...at(e));
    if (e.buttons & 2) M._web_right(MOVED, ...at(e)), M._web_look(e.movementX, e.movementY);
  });
  const up = e => {
    if (e.pointerType === "mouse" && e.button === 2) return M._web_right(ENDED, ...at(e));
    if (fingers.has(e.pointerId)) M._web_touch(fingers.get(e.pointerId), ENDED, ...at(e)), fingers.delete(e.pointerId);
  };
  c.addEventListener("pointerup", up), c.addEventListener("pointercancel", up);
  c.addEventListener("contextmenu", e => e.preventDefault());
  c.addEventListener("wheel", e => { e.preventDefault(), e.deltaY && M._web_wheel(-Math.sign(e.deltaY)); }, { passive: false });

  // pads: the standard layout's buttons as bind.h's BP_A.. (the triggers and the left stick are axes there)
  const BP = [0, 1, 2, 3, 8, 9, , , 4, 5, 6, 7, 10, 11, 12, 13], shaken = [0, 0, 0, 0];
  let full = 0, owed = false;
  const goFull = () => navigator.userActivation?.isActive === false ? void (owed = true) : document.documentElement.requestFullscreen().then(() => { owed = false; }, () => { owed = true; }); // (refused at the start of the game: at the next key or click then)
  for (const e of ["pointerdown", "keydown"]) addEventListener(e, () => owed && goFull());
  const tick = () => {
    const pads = navigator.getGamepads();
    for (let s = 0; s < 4; ++s) {
      const p = pads[s];
      let bits = 0;
      if (p) {
        p.buttons.forEach((b, i) => { if (b.pressed && BP[i] !== undefined) bits |= 1 << BP[i]; });
        for (let a = 0; a < 4; ++a) M._web_axis(s, a, p.axes[a] || 0);
        M._web_axis(s, 4, p.buttons[6]?.value || 0), M._web_axis(s, 5, p.buttons[7]?.value || 0);
        const low = M._web_rumble(s, 0), high = M._web_rumble(s, 1), now = performance.now();
        if ((low || high) && now - shaken[s] > 80) shaken[s] = now, p.vibrationActuator?.playEffect("dual-rumble", { duration: 120, strongMagnitude: Math.min(1, low), weakMagnitude: Math.min(1, high) }).catch(() => {});
      }
      M._web_pad(s, p ? 1 : 0, bits);
    }
    const want = M._web_fullscreen(); // OPTIONS > WINDOW MODE
    if (want !== full) full = want, want ? goFull() : document.fullscreenElement && document.exitFullscreen();
    c.style.cursor = M._web_hide_cursor() ? "none" : "";
    requestAnimationFrame(tick);
  };
  tick();
}

// ---- the buttons ----
$("download").onclick = () => start({ url: new URL("data.zip", location).href, size: host.data });
$("zip").onclick = () => $("zipfile").click();
$("folder").onclick = () => $("folderfiles").click();
$("zipfile").onchange = e => e.target.files[0] && start({ zip: e.target.files[0] });
$("folderfiles").onchange = e => e.target.files.length && start({ files: [...e.target.files].map(file => ({ file, path: file.webkitRelativePath })) });
$("play").onclick = play;
$("remove").onclick = async () => {
  if (!confirm("Remove the game data from this browser? Your save stays.")) return;
  const t = await top_();
  for (const n of ["data.ok", "import.log"]) await t.removeEntry(n).catch(() => {});
  await t.removeEntry("data", { recursive: true }).catch(() => {});
  home();
};

(async () => {
  if (!crossOriginIsolated) return fail("This page must be served with the COOP and COEP headers (serve.py does it), over https or from localhost.");
  if (!navigator.storage?.getDirectory) return fail("This browser gives no private storage (a private window?).");
  build = await (await fetch("build.json")).json();
  host = await fetch("host.json").then(r => r.ok ? r.json() : host).catch(() => host);
  home();
})().catch(e => fail(e.message));
