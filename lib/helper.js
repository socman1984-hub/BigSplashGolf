// Helper mode (OTG_HELPER=1): the server running hidden for the Unreal game, which finds, builds
// and edits courses through it (unreal/OpenTeeGolf: UOTGHelperSubsystem). No launch monitor
// listeners (the game has its own), and the export to Unreal runs in a headless browser: the web
// game opened at /?export=<course id> loads the course out of sight, exports it (export-unreal.js)
// and reports how far it is (POST /api/helper/progress), which the game reads (GET /api/helper/job).

import { spawn, execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

export const HELPER = process.env.OTG_HELPER === '1';

const MAC_BROWSERS = ['Google Chrome', 'Microsoft Edge', 'Chromium'];
const BROWSERS = (process.platform === 'darwin' ? [
  process.env.OTG_BROWSER,
  ...['/Applications', path.join(os.homedir(), 'Applications')].flatMap((d) => MAC_BROWSERS.map((b) => path.join(d, `${b}.app`, 'Contents', 'MacOS', b))),
] : [
  process.env.OTG_BROWSER,
  path.join(process.env['ProgramFiles(x86)'] || 'C:\\Program Files (x86)', 'Microsoft', 'Edge', 'Application', 'msedge.exe'),
  path.join(process.env.ProgramFiles || 'C:\\Program Files', 'Microsoft', 'Edge', 'Application', 'msedge.exe'),
  path.join(process.env.ProgramFiles || 'C:\\Program Files', 'Google', 'Chrome', 'Application', 'chrome.exe'),
  path.join(process.env.LOCALAPPDATA || '', 'Google', 'Chrome', 'Application', 'chrome.exe'),
]).filter(Boolean);
export const findBrowser = () => BROWSERS.find((b) => { try { return fs.statSync(b).isFile(); } catch { return false; } }) || null;

// The one export at a time: { course, state: 'start' | 'run' | 'done' | 'failed', frac, msg, started, updated }
// (attempt: the browser on it now - see tryWay)
let job = null, browser = null, timer = null, profile = null, attempt = null;
// (what test/export-test.js puts its own in place of)
export const hooks = {
  spawn, browsers: BROWSERS,
  limits: {
    max: 45 * 60e3,             // (a big course used to take 10-20 minutes; a minute or two now, more while the Unreal game is running)
    quiet: 4 * 60e3,            // (no report for this long: the page has hung)
    first: 60e3,                // (the page not even open: another browser may do better)
    opened: 90e3,               // (open, but the course not started on)
    closed: 15e3,               // (the browser gone, and nothing from the page since)
    check: 2500,
  },
};

export const jobState = () => (job ? { ...job, seconds: Math.round((Date.now() - job.started) / 1000) } : { state: 'none' });

// Browsers left from an export that never finished (the game closed mid-way): every process on an
// OpenTeeGolf-export-* profile, and the profiles (when the helper starts)
const killMatching = (leaf) => {
  if (process.platform === 'darwin') {
    try { execFileSync('/usr/bin/pkill', ['-9', '-f', leaf], { stdio: 'ignore', timeout: 20000 }); } catch { /* none */ }
    return;
  }
  if (process.platform !== 'win32') return;
  const ps = `Get-CimInstance Win32_Process | Where-Object { $_.CommandLine -like '*${leaf.replace(/'/g, '')}*' -and ($_.Name -eq 'msedge.exe' -or $_.Name -eq 'chrome.exe') } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }`;
  try { execFileSync('powershell.exe', ['-NoProfile', '-NonInteractive', '-Command', ps], { stdio: 'ignore', windowsHide: true, timeout: 20000 }); } catch { /* none */ }
};
// (only those whose helper is gone: the profile is named after its helper, OpenTeeGolf-export-<pid>-..;
// another copy of the game may be exporting right now, and its browser must be left alone)
const alive = (pid) => { try { process.kill(pid, 0); return true; } catch (err) { return err.code === 'EPERM'; } };
export function cleanStale() {
  for (const d of fs.readdirSync(os.tmpdir()).filter((n) => n.startsWith('OpenTeeGolf-export-'))) {
    const pid = +(d.match(/^OpenTeeGolf-export-(\d+)-/) || [])[1];
    if (pid && alive(pid)) continue;
    killMatching(d);
    fs.rm(path.join(os.tmpdir(), d), { recursive: true, force: true }, () => {});
  }
  // (browsers on a profile already gone, from versions that named them otherwise)
  killMatching('OpenTeeGolf-export-browser');
}

// The browser goes: every process using this export's own profile folder (Edge starts itself
// again as it opens, so the process started here may already have gone, its browser running on)
function stopBrowser() {
  clearInterval(timer);
  timer = null;
  if (browser && browser.exitCode === null) browser.kill('SIGKILL');
  browser = null;
  const dir = profile;
  profile = null;
  if (!dir) return;
  killMatching(path.basename(dir));
  setTimeout(() => fs.rm(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 500 }, () => {}), 1500).unref();
}

function finish(state, msg) {
  if (!job || job.state === 'done' || job.state === 'failed') return;
  Object.assign(job, { state, msg, updated: Date.now(), ...(state === 'done' ? { frac: 1 } : {}) });
  console.log(`[helper] export of ${job.course}: ${state}${msg ? ` (${msg})` : ''}`);
  if (state === 'done' && attempt) remember(attempt);
  attempt = null;
  stopBrowser();
}

// The ways to try, one after the other: each browser on this computer hidden, then the first of
// them in a window of its own (on some computers a hidden browser never opens the page, while an
// ordinary window does). The one that worked last time goes first.
const isFile = (f) => { try { return fs.statSync(f).isFile(); } catch { return false; } };
const kindOf = (exe) => path.basename(exe).toLowerCase();
export function exportWays(browsers, last = null, visible = false) {
  const own = browsers.filter((b, i) => browsers.findIndex((x) => kindOf(x) === kindOf(b)) === i);
  const ways = [...(visible ? [] : own.map((exe) => ({ exe, visible: false }))), ...own.slice(0, 1).map((exe) => ({ exe, visible: true }))];
  const i = last ? ways.findIndex((w) => w.exe === last.exe && w.visible === last.visible) : -1;
  return i > 0 ? [ways[i], ...ways.filter((_, k) => k !== i)] : ways;
}

// Kept for a while only: an update of the browser or the graphics driver may mend the hidden one
const KEEP_WAY_MS = 14 * 24 * 3600e3;
const wayFile = () => path.join(process.env.OTG_DATA_DIR || path.join(import.meta.dirname, '..', 'data'), 'export-browser.json');
function lastWay() {
  try {
    const w = JSON.parse(fs.readFileSync(wayFile(), 'utf8'));
    return Date.now() - w.at < KEEP_WAY_MS ? w : null;
  } catch { return null; }
}
function remember({ way, first }) {
  try {
    // (the usual way worked: nothing to keep. One kept already: its date stays, so that it runs out)
    if (first && !lastWay()) { fs.rmSync(wayFile(), { force: true }); return; }
    if (first) return;
    fs.mkdirSync(path.dirname(wayFile()), { recursive: true });
    fs.writeFileSync(wayFile(), JSON.stringify({ exe: way.exe, visible: way.visible, at: Date.now() }));
  } catch (err) { console.log(`[helper] the browser that worked wasn't kept: ${err.message}`); }
}

const nameOf = (w) => `${{ 'msedge.exe': 'Edge', 'chrome.exe': 'Chrome' }[kindOf(w.exe)] || path.basename(w.exe)}${w.visible ? ' in a window' : ', hidden'}`;
// (its version: the folder beside the program, named after it)
const versionOf = (exe) => {
  try { return fs.readdirSync(path.dirname(exe)).filter((n) => /^\d+(\.\d+){3}$/.test(n)).sort((a, b) => a.localeCompare(b, 'en', { numeric: true })).pop() || ''; } catch { return ''; }
};

// The browser didn't get anywhere: why, in the log (the game's helper.log), and the next way
function giveUp(why) {
  const a = attempt;
  if (!a || !job) return;
  attempt = null;
  console.log(`[helper] ${nameOf(a.way)}: ${why}. ${a.opened ? 'The page had opened' : 'The page never opened'}; ${a.exit || 'the browser was still running'}`);
  for (const l of a.said) console.log(`[helper]   it said: ${l}`);
  stopBrowser();
  if (a.rest.length) return tryWay(a.rest, a.port, a.n + 1);
  finish('failed', a.way.visible && a.exit
    ? 'The browser window getting it ready closed before it was done. Try again and leave the window open; if it keeps happening, send us helper.log on the Discord.'
    : 'No browser on this computer could get it ready. Update Edge or Chrome and your graphics driver, then try again; if it keeps happening, send us helper.log on the Discord.');
}

function tryWay(ways, port, n) {
  const [way, ...rest] = ways;
  const started = Date.now();
  const a = attempt = { way, rest, port, n, first: n === 1, started, opened: 0, reported: 0, exited: 0, exit: '', said: [] };
  // (a profile of its own each time: a browser still running on an old one would take the page)
  profile = path.join(os.tmpdir(), `OpenTeeGolf-export-${process.pid}-${started.toString(36)}-${n}`);
  fs.mkdirSync(profile, { recursive: true });
  const url = `http://localhost:${port}/?export=${encodeURIComponent(job.course)}&try=${n}`;
  const args = [
    ...(way.visible ? [] : ['--headless=new']),
    `--user-data-dir=${profile}`, '--no-first-run', '--no-default-browser-check', '--disable-extensions',
    '--enable-unsafe-webgpu', '--enable-gpu', '--ignore-gpu-blocklist',
    '--disable-background-timer-throttling', '--disable-renderer-backgrounding', '--disable-backgrounding-occluded-windows',
    '--enable-logging=stderr', '--window-size=1280,800', url,
  ];
  Object.assign(job, { state: 'start', try: n, updated: started, msg: way.visible ? 'Getting it ready in a browser window: leave the window open, it closes by itself'
    : n > 1 ? 'The browser didn\'t answer: trying another…' : 'Starting the export…' });
  console.log(`[helper] exporting ${job.course} with ${nameOf(way)} ${versionOf(way.exe)}${n > 1 ? ` (try ${n})` : ''}`);
  const b = browser = hooks.spawn(way.exe, args, { stdio: ['ignore', 'ignore', 'pipe'], windowsHide: !way.visible });
  b.on('error', (err) => { if (attempt === a) giveUp(`it didn't start: ${err.message}`); });
  // (Edge may hand the page to a browser already running and exit at once: only a quiet page counts)
  b.on('exit', (code, signal) => { a.exited = Date.now(); a.exit = `the browser closed after ${Math.round((a.exited - started) / 1000)} s (${signal || `code ${code}`})`; });
  // (the last few errors the browser wrote, for the log if it fails)
  let part = '';
  b.stderr?.setEncoding('utf8').on('data', (t) => {
    const lines = (part + t).split(/\r?\n/);
    part = lines.pop().slice(-2000);
    for (const l of lines) if (/:(ERROR|FATAL):|:(ERROR|FATAL)\b/.test(l)) a.said.push(l.slice(0, 300));
    a.said.splice(0, a.said.length - 8);
  });
  b.stderr?.on('error', () => {});
  timer = setInterval(() => {
    if (attempt !== a) return;
    const now = Date.now(), L = hooks.limits;
    if (now - job.started > L.max) return finish('failed', 'The export took too long');
    // (closed, and the page not heard from since)
    if (a.exited && now - Math.max(a.exited, a.reported, a.opened) > L.closed) return giveUp('it closed');
    const quiet = now - job.updated;
    // (nothing left to try: a slow computer gets the whole wait)
    if (!a.reported && rest.length && quiet > (a.opened ? L.opened : L.first)) return giveUp(`no answer in ${Math.round((now - started) / 1000)} s`);
    if (quiet > L.quiet) giveUp(`nothing heard for ${Math.round(quiet / 1000)} s${a.reported ? `, last: ${job.msg}` : ''}`);
  }, hooks.limits.check);
  timer.unref();
}

// Start exporting a course (the browser at /?export=<id> on this server's own port)
export function startExport(course, port, { visible = false } = {}) {
  if (job && (job.state === 'start' || job.state === 'run')) return { error: `Already exporting ${job.course}` };
  const ways = exportWays(hooks.browsers.filter(isFile), lastWay(), visible);
  if (!ways.length) return { error: process.platform === 'darwin' ? 'Getting a course ready needs Google Chrome or Microsoft Edge: install one of them, then try again' : 'No Edge or Chrome on this computer to export with' };
  job = { course, state: 'start', frac: 0, msg: '', started: Date.now(), updated: Date.now() };
  tryWay(ways, port, 1);
  return { ok: true, job: jobState() };
}

// A report from the page (main.js helperReport; index.html: 'open' as the page opens, 'error' for
// an error nothing caught). attempt: which try's page it is (none: opened by hand)
export function progress({ course, state, frac, msg, attempt: from }) {
  if (!job || job.course !== course || job.state === 'done' || job.state === 'failed') return;
  // (the last word of a browser already given up on)
  if (from && +from !== job.try) return;
  if (state === 'open') { if (attempt) attempt.opened = job.updated = Date.now(); return; }
  if (state === 'error') { console.log(`[helper] error in the page: ${String(msg).slice(0, 300)}`); return; }
  if (state === 'done' || state === 'failed') return finish(state, String(msg || ''));
  if (attempt) attempt.reported = Date.now();
  Object.assign(job, { state: 'run', frac: Math.max(job.frac, Math.min(1, +frac || 0)), msg: String(msg || job.msg).slice(0, 300), updated: Date.now() });
}

// An export the queue waits for (lib/queue.js): resolved when it's in the game, rejected if not
export const exportBusy = () => !!job && (job.state === 'start' || job.state === 'run');
export function exportCourse(course, port, onProgress) {
  return new Promise((resolve, reject) => {
    const r = startExport(course, port);
    if (r.error) return reject(new Error(r.error));
    const mine = job;
    let last = '';
    const t = setInterval(() => {
      if (job !== mine) { clearInterval(t); return reject(new Error('Another export took its place')); }
      const key = `${mine.frac}|${mine.msg}`;
      if (key !== last) { last = key; onProgress?.({ frac: mine.frac, msg: mine.msg }); }
      if (mine.state === 'done') { clearInterval(t); resolve(); }
      else if (mine.state === 'failed') { clearInterval(t); reject(new Error(mine.msg || 'It did not work')); }
    }, 1000);
  });
}

export function cancelExport() {
  finish('failed', 'Cancelled');
}

// Builds and updates of courses (server.js broadcasts 'build' events; the game asks for the latest):
// { jobId: { msg, step, done, error, courseId, needsReview, log: [last messages] } }
const builds = new Map();
export function noteBuild(e) {
  const b = builds.get(e.jobId) || { msg: '', step: null, done: false, error: null, courseId: null, log: [], started: Date.now() };
  if (e.msg) { b.msg = e.msg; b.log.push(e.msg); if (b.log.length > 40) b.log.shift(); }
  if (e.step) b.step = e.step;
  if (e.done) Object.assign(b, { done: true, courseId: e.courseId, needsReview: !!e.needsReview });
  if (e.error) b.error = e.error;
  builds.set(e.jobId, b);
  if (builds.size > 20) builds.delete(builds.keys().next().value);
}
export const buildState = (id) => builds.get(id) || { error: 'No such build' };

// The game that started this helper (OTG_PARENT_PID): when it's gone, so is the helper
export function watchParent() {
  const pid = +process.env.OTG_PARENT_PID;
  if (!pid) return;
  setInterval(() => {
    try { process.kill(pid, 0); } catch { console.log('[helper] the game has closed'); stopBrowser(); process.exit(0); }
  }, 3000).unref();
}

process.on('exit', stopBrowser);

// Map tiles for the game's world map (SOTGCourseBuilder): the web builder's two layers - the
// OpenStreetMap map and Esri's aerial photos - fetched once, kept on disk, and the file's path
// handed to the game, which loads it from there. (OpenStreetMap's tile policy: a clear user agent,
// and tiles kept rather than fetched again.)
const TILE_URLS = {
  map: (z, x, y) => `https://tile.openstreetmap.org/${z}/${x}/${y}.png`,
  photo: (z, x, y) => `https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/${z}/${y}/${x}`,
};
const tileWaits = new Map();
export async function ensureTile(dataDir, ua, layer, z, x, y) {
  if (!TILE_URLS[layer] || !(z >= 0 && z <= 19) || !(x >= 0 && x < 2 ** z) || !(y >= 0 && y < 2 ** z)) throw new Error('No such tile');
  const file = path.join(dataDir, 'tiles', layer, String(z), String(x), `${y}.${layer === 'map' ? 'png' : 'jpg'}`);
  if (fs.existsSync(file)) return file;
  if (tileWaits.has(file)) return tileWaits.get(file);
  const p = (async () => {
    const res = await fetch(TILE_URLS[layer](z, x, y), { headers: { 'User-Agent': ua }, signal: AbortSignal.timeout(20000) });
    if (!res.ok) throw new Error(`Tile ${z}/${x}/${y}: HTTP ${res.status}`);
    const buf = Buffer.from(await res.arrayBuffer());
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file + '.part', buf);
    fs.renameSync(file + '.part', file);
    return file;
  })().finally(() => tileWaits.delete(file));
  tileWaits.set(file, p);
  return p;
}
