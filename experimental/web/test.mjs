// Runs the built site in a headless browser of its own and writes its log and pictures. Needs Node 22+ and a Chromium browser (BROWSER=...).
//   node test.mjs --profile=DIR [--import=ZIP|FOLDER|host] [--save=DIR] [--q='MT3DX_SCRIPT=...&...'] [--for=SECONDS] [--shots=10,20] [--out=DIR] [--size=1280x720] [--eval=JS]
// --profile keeps the imported data between runs; --save copies a save folder in first (never the real one: a copy is read, not written).
import { spawn } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
const A = Object.fromEntries(process.argv.slice(2).map(a => { const i = a.indexOf("="); return i < 0 ? [a.slice(2), "1"] : [a.slice(2, i), a.slice(i + 1)]; }));
const here = import.meta.dirname, out = path.resolve(A.out || "build/test"), profile = path.resolve(A.profile || "build/profile"), port = +A.port || 8100 + [...profile].reduce((n, c) => (n * 31 + c.charCodeAt(0)) % 800, 0); // (storage belongs to the port too: one for each profile)
const [w, h] = (A.size || "1280x720").split("x").map(Number), sleep = s => new Promise(r => setTimeout(r, s * 1000));
fs.rmSync(out, { recursive: true, force: true }), fs.mkdirSync(out, { recursive: true });
const server = A.url ? { kill() {} } : spawn("python3", [path.join(here, "serve.py"), "--port", port, ...(A.site ? ["--site", path.resolve(A.site)] : [])], { stdio: "ignore" }); // (--url=: a host that runs already)
const browser = spawn(process.env.BROWSER || "/opt/brave-origin-bin/brave", ["--headless=new", "--remote-debugging-port=0", `--user-data-dir=${profile}`, `--window-size=${w},${h}`, "--mute-audio",
  "--autoplay-policy=no-user-gesture-required", ...(A.gpu ?? "--use-gl=angle --use-angle=gl-egl --ignore-gpu-blocklist").split(" "), "--no-first-run", "about:blank"], { stdio: ["ignore", "ignore", "pipe"] });
if (A.import) fs.mkdirSync(profile, { recursive: true }), fs.writeFileSync(path.join(profile, "port"), String(port)); // (storage belongs to host and port: a copy of the profile needs the same one)
const logf = fs.createWriteStream(path.join(out, "log.txt")), t0 = Date.now(), log = t => logf.write(`${((Date.now() - t0) / 1000).toFixed(1)} ${t}\n`);
let bad = 0;
const stop = async code => { if (browser.exitCode === null) { const gone = new Promise(r => browser.once("exit", r)); browser.kill(), await gone; } server.kill(), logf.end(() => process.exit(code)); };
process.on("SIGTERM", () => stop(3)), process.on("SIGINT", () => stop(3));
const base = await new Promise((ok, no) => { let s = ""; browser.stderr.on("data", d => { s += d; const m = /ws:\/\/\S+/.exec(s); if (m) ok(m[0]); }); browser.on("exit", () => no(Error("the browser did not start: " + s))); });
const ws = new WebSocket(base);
await new Promise(r => { ws.onopen = r; });
let id = 0, session;
const wait = new Map(), send = (method, params = {}) => new Promise((ok, no) => { wait.set(++id, { ok, no }); ws.send(JSON.stringify({ id, method, params, sessionId: session })); });
ws.onmessage = ({ data }) => {
  const m = JSON.parse(data);
  if (m.id) { const p = wait.get(m.id); wait.delete(m.id); return m.error ? p.no(Error(m.error.message)) : p.ok(m.result); }
  if (m.method === "Runtime.consoleAPICalled") log(m.params.args.map(a => a.value ?? a.description).join(" "));
  if (m.method === "Runtime.exceptionThrown") ++bad, log("EXCEPTION " + (m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text));
  if (m.method === "Log.entryAdded") log(`${m.params.entry.level} ${m.params.entry.text}`);
  if (m.method === "Page.javascriptDialogOpening") send("Page.handleJavaScriptDialog", { accept: true });
};
const js = async e => { const r = await send("Runtime.evaluate", { expression: e, awaitPromise: true, returnByValue: true }); if (r.exceptionDetails) throw Error(r.exceptionDetails.exception?.description || r.exceptionDetails.text); return r.result.value; };
const shot = async name => { const r = await send("Page.captureScreenshot", { format: "png" }); fs.writeFileSync(path.join(out, name + ".png"), Buffer.from(r.data, "base64")); };
const copied = async t => {
  for (let k = 0; ; ++k) {
    await sleep(0.5);
    const s = await js(`JSON.stringify({ error: $("error").hidden ? "" : $("error").textContent, busy: !$("busy").hidden, ready: !$("ready").hidden, at: $("detail").textContent })`).then(JSON.parse);
    if (k % 10 === 0) log("import: " + s.at);
    if (A.cut && (Date.now() - t) / 1000 > A.cut) { console.log("import cut at", s.at); break; }
    if (s.error || s.ready) { console.log(`import: ${s.error || "done"}, ${((Date.now() - t) / 1000).toFixed(1)} s`); break; }
  }
};
try {
  const { targetInfos } = await send("Target.getTargets"), { sessionId } = await send("Target.attachToTarget", { targetId: targetInfos.find(t => t.type === "page").targetId, flatten: true });
  session = sessionId;
  await send("Target.setAutoAttach", { autoAttach: false, waitForDebuggerOnStart: false, flatten: true }), await Promise.all(["Page", "Runtime", "Log", "DOM"].map(d => send(d + ".enable")));
  await send("Browser.setDownloadBehavior", { behavior: "allow", downloadPath: out }), await send("Page.setInterceptFileChooserDialog", { enabled: true });
  await send("Emulation.setDeviceMetricsOverride", { width: w, height: h, deviceScaleFactor: A.phone ? 2.75 : 1, mobile: !!A.phone });
  if (A.phone) await send("Emulation.setTouchEmulationEnabled", { enabled: true, maxTouchPoints: 5 }), await send("Emulation.setEmulatedMedia", { features: [{ name: "pointer", value: "coarse" }, { name: "any-pointer", value: "coarse" }] });
  const url = A.url || `http://localhost:${port}/`;
  await send("Page.navigate", { url }), await sleep(1.5);
  if (A.proceed) await js(`document.querySelector("#proceed-link")?.click()`), await sleep(2); // (the warning about our own certificate, as a player passes it)
  if (A.import === "host") A.import = "", await js(`$("download").click()`), await copied(Date.now());
  if (A.import) {
    const dir = fs.statSync(A.import).isDirectory(), abs = path.resolve(A.import);
    const files = dir ? fs.readdirSync(abs, { recursive: true, withFileTypes: true }).filter(f => f.isFile()).map(f => path.join(f.parentPath, f.name)) : [abs];
    if (dir) await js(`document.body.append(Object.assign(document.createElement("input"), { type: "file", multiple: true, id: "t" }))`); // (a folder input gets no files over this protocol: the files by hand, their paths given beside)
    const { root } = await send("DOM.getDocument"), { nodeId } = await send("DOM.querySelector", { nodeId: root.nodeId, selector: dir ? "#t" : "#zipfile" });
    const t = Date.now();
    await send("DOM.setFileInputFiles", { nodeId, files });
    if (dir) await js(`{ const p = ${JSON.stringify(files.map(f => path.relative(path.dirname(abs), f)))}; start({ files: [...$("t").files].map((file, i) => ({ file, path: p[i] })) }) }`);
    await copied(t);
    await shot("import");
  }
  if (A.save) {
    const files = fs.readdirSync(A.save, { recursive: true, withFileTypes: true }).filter(f => f.isFile() && !/log.*\.txt$/.test(f.name)).map(f => path.join(f.parentPath, f.name));
    for (const f of files) await js(`(async () => { const o = await (await fileAt(${JSON.stringify("/opfs/save/" + path.relative(A.save, f))})).createWritable(); await o.write(Uint8Array.from(atob("${fs.readFileSync(f).toString("base64")}"), c => c.charCodeAt(0))); await o.close(); })()`);
    console.log("save:", files.length, "files");
  }
  if (A.q !== undefined) {
    await send("Page.navigate", { url: `${url}?play&${A.q}` });
    const from = Date.now(), shots = (A.shots || "").split(",").filter(Boolean).map(Number);
    const input = (A.input || "").split(",").filter(Boolean).map(i => i.split(":")); // SECONDS:key:Enter, SECONDS:click:X:Y, SECONDS:tap:X:Y, SECONDS:hold:ArrowUp:SECONDS, SECONDS:file:PATH (the save to import), SECONDS:shot:NAME
    const act = async (what, a, b) => {
      const pt = { x: +a, y: +b }, key = type => send("Input.dispatchKeyEvent", { type, code: a, key: a.replace(/^Key|^Digit/, ""), windowsVirtualKeyCode: { Enter: 13, Escape: 27, ArrowLeft: 37, ArrowUp: 38, ArrowRight: 39, ArrowDown: 40, Space: 32 }[a] ?? a.charCodeAt(a.length - 1) });
      if (what === "key") await key("rawKeyDown"), await sleep(0.08), await key("keyUp");
      if (what === "hold") await key("rawKeyDown"), setTimeout(() => key("keyUp"), b * 1000);
      if (what === "click") for (const type of ["mouseMoved", "mousePressed", "mouseReleased"]) await send("Input.dispatchMouseEvent", { type, ...pt, button: type === "mouseMoved" ? "none" : "left", clickCount: 1 }), await sleep(0.08);
      if (what === "file") { const { root } = await send("DOM.getDocument"), { nodeId } = await send("DOM.querySelector", { nodeId: root.nodeId, selector: "#savefile" }); await send("DOM.setFileInputFiles", { nodeId, files: [path.resolve(a)] }); }
      if (what === "shot") await shot(a);
      if (what === "tap") await send("Input.dispatchTouchEvent", { type: "touchStart", touchPoints: [pt] }), await sleep(0.08), await send("Input.dispatchTouchEvent", { type: "touchEnd", touchPoints: [] });
    };
    let started = false;
    while ((Date.now() - from) / 1000 < (A.for || 30)) {
      await sleep(0.25);
      const t = (Date.now() - from) / 1000;
      if (!started && await js(`document.title === "Fura3DXPlus" || !$("error").hidden`)) started = true, log(`== the game is up after ${t.toFixed(1)} s`);
      if (!started && t > 20) throw Error("the game did not start (no data in this profile?)");
      while (input.length && t >= +input[0][0]) await act(...input.shift().slice(1));
      if (t >= shots[0]) await shot(String(shots.shift()).padStart(3, "0"));
      if (await js(`!$("front").hidden && !$("error").hidden`)) { ++bad, log("PAGE " + await js(`$("error").textContent`)), await shot("error"); break; }
      if (started && await js(`document.title !== "Fura3DXPlus"`)) break; // (it left: MT3DX_AUTOQUIT)
    }
  }
  if (A.eval) console.log(await js(A.eval));
} catch (e) { ++bad, console.log("FAILED", e.message); }
stop(bad ? 1 : 0);
