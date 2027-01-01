// "Set it up for me" (the How to lesson on building from photos): connects the Claude desktop app and
// Blender so the player doesn't have to edit files or drag links about. Asked for in the game, never done
// by itself. Two parts:
//   Claude   the game's entry (mcp-stdio.js) put in claude_desktop_config.json, everything already in it
//            kept, a copy of the old file left beside it. Claude writes that file too, so it has to be
//            closed while we do.
//   Blender  Blender Lab's own MCP add-on, installed by Blender itself from lab.blender.org, and Allow
//            Online Access turned on (the add-on doesn't run without). Blender saves its preferences when
//            it closes, so it has to be closed too.
// A part whose program is still open waits for the player to close it; nothing is ever closed for them.
// Windows only. Testing: OTG_SETUP_TEST=<folder> uses that folder in place of the player's own.

import fs from 'node:fs';
import path from 'node:path';
import net from 'node:net';
import { execFile } from 'node:child_process';

const REPO = 'https://lab.blender.org/', CONFIG = 'claude_desktop_config.json', OURS = 'bigsplashgolf';
const MIN_BLENDER = [5, 1];

const isDir = (d) => { try { return fs.statSync(d).isDirectory(); } catch { return false; } };
const isFile = (f) => { try { return fs.statSync(f).isFile(); } catch { return false; } };
const list = (d) => { try { return fs.readdirSync(d); } catch { return []; } };
const when = (f) => { try { return fs.statSync(f).mtimeMs; } catch { return 0; } };
const wait = (ms) => new Promise((r) => setTimeout(r, ms));
const slash = (s) => String(s).replace(/\\/g, '/');
const same = (a, b) => slash(a).toLowerCase() === slash(b).toLowerCase();
const plain = (o) => !!o && typeof o === 'object' && !Array.isArray(o);

function run(exe, args, { env, timeout = 60000 } = {}) {
  return new Promise((resolve) => {
    execFile(exe, args, { env: env || process.env, timeout, windowsHide: true, maxBuffer: 8e6, encoding: 'utf8' },
      (err, out, errOut) => resolve({ ok: !err, out: String(out || ''), err: String(errOut || ''), why: err ? err.message : '' }));
  });
}

// ---- Claude's settings file

// Where the desktop app keeps its data: a folder of its own under Local, or the older places. The one used last
export function claudeFolder({ local, roaming }) {
  const dirs = [
    ...list(path.join(local, 'Claude-Data')).filter((n) => /^claude/i.test(n)).map((n) => path.join(local, 'Claude-Data', n)),
    ...list(path.join(local, 'Packages')).filter((n) => /^Claude_/i.test(n)).map((n) => path.join(local, 'Packages', n, 'LocalCache', 'Roaming', 'Claude')),
    path.join(roaming, 'Claude'),
  ].filter(isDir);
  const used = (d) => Math.max(...['Local State', 'Preferences', 'config.json', CONFIG].map((f) => when(path.join(d, f))));
  return dirs.map((d) => [used(d), d]).filter(([t]) => t > 0).sort((a, b) => b[0] - a[0])[0]?.[1] || '';
}

function readConfig(file) {
  if (!isFile(file)) return { text: '', data: {} };
  const text = fs.readFileSync(file, 'utf8'), body = text.replace(/^\uFEFF/, '').trim();
  if (!body) return { text, data: {} };
  let data = null;
  try { data = JSON.parse(body); } catch { /* said below */ }
  if (!plain(data) || (data.mcpServers !== undefined && !plain(data.mcpServers))) return { text, data: null };
  return { text, data };
}

const pointsAt = (e, entry) => plain(e) && same(e.command || '', entry.command) && Array.isArray(e.args) && same(e.args[0] || '', entry.args[0])
  && Object.entries(entry.env).every(([k, v]) => same(e.env?.[k] ?? '', v));

export function claudeState(dir, entry) {
  if (!dir) return 'none';
  let c;
  try { c = readConfig(path.join(dir, CONFIG)); } catch { return 'broken'; }
  if (!c.data) return 'broken';
  const e = c.data.mcpServers?.[OURS];
  return !e ? 'missing' : pointsAt(e, entry) ? 'ready' : 'old';
}

// The game's entry added, or brought up to date. Returns the copy of the old file ('' for none needed)
export function connectClaude(dir, entry) {
  const file = path.join(dir, CONFIG), { text, data } = readConfig(file);
  if (!data) throw new Error("Claude's settings file has a mistake in it, so the game left it alone. Ask for help on our Discord.");
  const servers = { ...data.mcpServers }, old = plain(servers[OURS]) ? servers[OURS] : {};
  if (pointsAt(old, entry)) return '';
  // (the entry's name before the game was renamed: the same program, twice)
  if (/mcp-stdio\.js$/i.test(String(servers.openteegolf?.args?.[0] || ''))) delete servers.openteegolf;
  servers[OURS] = { ...old, ...entry, env: { ...(plain(old.env) ? old.env : {}), ...entry.env } };
  let copy = '';
  if (text) {
    const at = new Date().toISOString().slice(0, 19).replace(/[-:]/g, '').replace('T', '-');
    copy = path.join(dir, `claude_desktop_config.before-big-splash-golf-${at}.json`);
    fs.copyFileSync(file, copy);
  }
  const tmp = `${file}.bsg-tmp`;
  try {
    fs.writeFileSync(tmp, `${JSON.stringify({ ...data, mcpServers: servers }, null, 2)}\n`);
    fs.renameSync(tmp, file);
  } finally { fs.rmSync(tmp, { force: true }); }
  return copy;
}

// ---- Blender

const versionOf = (s) => { const m = /(\d+)\.(\d+)/.exec(s); return m ? [+m[1], +m[2]] : [0, 0]; };
const newer = (a, b) => a[0] - b[0] || a[1] - b[1];

async function findBlender() {
  const found = new Map();
  const add = (exe) => { if (exe && isFile(exe)) found.set(exe.toLowerCase(), exe); };
  for (const pf of new Set([process.env.ProgramFiles, process.env.ProgramW6432, process.env['ProgramFiles(x86)']].filter(Boolean))) {
    const bf = path.join(pf, 'Blender Foundation');
    for (const n of list(bf)) add(path.join(bf, n, 'blender.exe'));
    add(path.join(pf, 'Steam', 'steamapps', 'common', 'Blender', 'blender.exe'));
  }
  // (installed somewhere else: Windows' list of programs)
  if (!found.size) for (const root of ['HKLM', 'HKCU']) {
    const r = await run('reg.exe', ['query', `${root}\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall`, '/s', '/f', 'Blender', '/d'], { timeout: 15000 });
    for (const m of r.out.matchAll(/InstallLocation\s+REG_SZ\s+(.+?)\s*$/gm)) add(path.join(m[1], 'blender.exe'));
  }
  // (the version: the folder beside the program that holds its scripts)
  const all = [...found.values()].map((exe) => ({ exe, v: list(path.dirname(exe)).filter((n) => /^\d+\.\d+$/.test(n)).map(versionOf).sort(newer).pop() || versionOf(path.basename(path.dirname(exe))) }));
  return all.sort((a, b) => newer(b.v, a.v))[0] || null;
}

const PROBE = `
import bpy, json
p = bpy.context.preferences
print("BSG:" + json.dumps({"online": bool(p.system.use_online_access), "on": [k for k in p.addons.keys() if k.startswith("bl_ext.") and k.endswith(".mcp")],
  "repos": [r.module for r in p.extensions.repos if r.enabled and r.use_remote_url and r.remote_url.rstrip("/") == "${REPO.replace(/\/$/, '')}"]}))`;
// (the preferences copied first; an add-on that's installed but turned off is turned on)
const FINISH = `
import bpy, os, shutil, addon_utils
f = os.path.join(bpy.utils.user_resource("CONFIG", create=True), "userpref.blend")
if os.path.isfile(f): shutil.copyfile(f, f[:-6] + ".before-big-splash-golf.blend")
p = bpy.context.preferences
p.system.use_online_access = True
if not any(k.startswith("bl_ext.") and k.endswith(".mcp") for k in p.addons.keys()):
    for m in addon_utils.modules():
        if m.__name__.startswith("bl_ext.") and m.__name__.endswith(".mcp"):
            addon_utils.enable(m.__name__, default_set=True); break
bpy.ops.wm.save_userpref()`;

const listening = (port) => new Promise((resolve) => {
  const s = net.connect({ port, host: '127.0.0.1' }), end = (v) => { s.destroy(); resolve(v); };
  s.setTimeout(400, () => end(false)); s.on('connect', () => end(true)); s.on('error', () => end(false));
});

// ---- both, for the game

export function createSetup({ root, coursesDir, gameDir, log = () => {}, test = process.env.OTG_SETUP_TEST || '', processes = null, patience = 600000 }) {
  const local = test ? path.join(test, 'Local') : process.env.LOCALAPPDATA || '', roaming = test ? path.join(test, 'Roaming') : process.env.APPDATA || '';
  const blenderEnv = test ? { ...process.env, BLENDER_USER_RESOURCES: path.join(test, 'Blender') } : process.env;
  // (an empty profile has to be there already, or Blender starts from the player's own)
  if (test) fs.mkdirSync(path.join(test, 'Blender'), { recursive: true });
  const supported = process.platform === 'win32';
  let mods = '', blender, probe = null, job = null, seen = { at: 0, v: null };
  const entry = () => ({ command: slash(process.execPath), args: [slash(path.join(root, 'mcp-stdio.js'))],
    env: { OTG_COURSES_DIR: slash(coursesDir), OTG_GAME_COURSES: slash(gameDir), ...(mods ? { OTG_MODS_DIR: slash(mods) } : {}) } });

  // Which of the two are open. (Claude Code's program is called claude.exe as well: the app is told by its folder)
  async function open() {
    if (processes) return processes();
    // (testing: the folder's open.txt names the programs that are "open")
    if (test) { let t = ''; try { t = fs.readFileSync(path.join(test, 'open.txt'), 'utf8'); } catch { /* none */ } return { claude: t.includes('claude'), blender: t.includes('blender') }; }
    if (Date.now() - seen.at < 1500 && seen.v) return seen.v;
    const r = await run('powershell.exe', ['-NoProfile', '-NonInteractive', '-Command', 'Get-Process claude,blender -ErrorAction SilentlyContinue | ForEach-Object { $_.ProcessName + "|" + $_.Path }; exit 0'], { timeout: 15000 });
    const rows = r.out.split(/\r?\n/).filter(Boolean);
    const v = { claude: rows.some((x) => /^claude\|.*\\(WindowsApps\\Claude_|AnthropicClaude\\)/i.test(x)), blender: rows.some((x) => /^blender\|/i.test(x)) };
    seen = { at: Date.now(), v };
    return v;
  }

  const inBlender = async (args, timeout) => run(blender.exe, args, { env: blenderEnv, timeout });
  async function look() {
    const r = await inBlender(['--background', '--python-expr', PROBE], 90000), m = /BSG:(\{.*\})/.exec(r.out);
    probe = m ? JSON.parse(m[1]) : null;
    return probe;
  }

  async function status({ fresh = false } = {}) {
    if (!supported) return { supported };
    if (fresh || blender === undefined) blender = await findBlender();
    const ok = !!blender && newer(blender.v, MIN_BLENDER) >= 0;
    // (Blender itself says what it's set to: a few seconds, so only when asked to look again)
    if (ok && fresh && !job?.busy) await look();
    const now = await open(), dir = claudeFolder({ local, roaming });
    return {
      supported,
      claude: { found: !!dir, open: now.claude, state: claudeState(dir, entry()) },
      blender: { found: !!blender, version: blender ? blender.v.join('.') : '', ok, open: now.blender, addon: !!probe?.on.length, online: !!probe?.online, known: !!probe, answers: now.blender && await listening(9876) },
      job: job && { busy: job.busy, waiting: job.waiting, message: job.message, error: job.error },
    };
  }

  async function setUpBlender() {
    // (a new Blender offers to bring the last one's settings over, but only while it has none of its own)
    const all = path.join(roaming, 'Blender Foundation', 'Blender'), v = blender.v.join('.');
    if (!test && !isFile(path.join(all, v, 'config', 'userpref.blend')) && list(all).some((n) => n !== v && isFile(path.join(all, n, 'config', 'userpref.blend'))))
      throw new Error(`Open Blender ${v} once so it can bring over your older settings, close it, and try again.`);
    if (!await look()) throw new Error("Blender didn't start. Open it once yourself, close it, and try again.");
    if (!probe.on.length) {
      const has = () => list(extensionsDir()).some((r) => isFile(path.join(extensionsDir(), r, 'mcp', 'blender_manifest.toml')));
      if (!has()) {
        job.message = "Getting Blender Lab's add-on";
        let repo = probe.repos[0];
        if (!repo) {
          repo = 'lab_blender_org';
          const r = await inBlender(['--online-mode', '--command', 'extension', 'repo-add', '--name', 'lab.blender.org', '--url', REPO, repo], 90000);
          if (!r.ok) { log(`[setup] ${r.out}\n${r.err}`); throw new Error("Blender couldn't add Blender Lab's page. Check you're online and try again."); }
        }
        const r = await inBlender(['--online-mode', '--command', 'extension', 'install', '-s', '-e', `${repo}.mcp`], 180000);
        if (!has()) { log(`[setup] ${r.out}\n${r.err}`); throw new Error("Blender couldn't get the add-on. Check you're online and try again."); }
      }
    }
    job.message = "Turning on Blender's settings";
    await inBlender(['--background', '--python-expr', FINISH], 90000);
    await look();
    if (!probe?.on.length || !probe.online) throw new Error("Blender's settings didn't take. Set it up by hand with the steps below.");
  }
  const extensionsDir = () => path.join(test ? path.join(test, 'Blender') : path.join(roaming, 'Blender Foundation', 'Blender', blender.v.join('.')), 'extensions');

  // (only 'claude': Blender isn't needed to compare a course with photos)
  async function work(j, only) {
    const parts = [];
    const dir = claudeFolder({ local, roaming });
    if (!dir) throw new Error('Claude isn\'t here yet. Install the Claude app, sign in, and try again.');
    if (!blender && only !== 'claude') blender = await findBlender();
    if (claudeState(dir, entry()) !== 'ready') parts.push({ needs: 'claude', what: 'Connecting Claude to the game', go: () => connectClaude(dir, entry()) });
    if (only !== 'claude' && blender && newer(blender.v, MIN_BLENDER) >= 0) parts.push({ needs: 'blender', what: 'Getting Blender ready', go: setUpBlender });
    const until = Date.now() + patience;
    while (parts.length && !j.stop) {
      seen.at = 0;
      const now = await open(), next = parts.findIndex((p) => !now[p.needs]);
      if (next < 0) {
        if (Date.now() > until) throw new Error('Stopped waiting. Press Set it up for me again when the programs are closed.');
        j.waiting = parts.map((p) => p.needs).join(',');
        j.message = parts.length > 1 ? 'Waiting for you to close Claude and Blender' : parts[0].needs === 'claude' ? 'Waiting for you to exit Claude' : 'Waiting for you to close Blender';
        await wait(1500);
        continue;
      }
      const [p] = parts.splice(next, 1);
      j.waiting = ''; j.message = p.what;
      await p.go();
    }
    j.message = j.stop ? '' : 'Done';
  }

  return {
    status,
    setMods(m) { if (typeof m === 'string' && path.isAbsolute(m)) mods = m; },
    start(only = '') {
      if (!supported) throw new Error('Only on Windows.');
      if (job?.busy) return;
      const j = job = { busy: true, stop: false, waiting: '', message: 'Starting', error: '' };
      work(j, only).catch((err) => { j.error = err.message; j.message = ''; }).finally(() => { j.busy = false; j.waiting = ''; });
    },
    stop() { if (job) job.stop = true; },
  };
}

// The game asks for this, and nothing else may: a web page's request to this computer says where it's
// from, and one that reached it by another name isn't the game's either
export function fromTheGame(req) {
  return !req.headers.origin && !req.headers['sec-fetch-site'] && /^(127\.0\.0\.1|localhost)(:\d+)?$/i.test(req.headers.host || '');
}
