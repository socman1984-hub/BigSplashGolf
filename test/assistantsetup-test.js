// "Set it up for me" (lib/assistantsetup.js) on throwaway folders: what's in Claude's settings file is kept,
// a broken one is left alone, and nothing is done while a program is open. With --blender it also runs the
// Blender on this computer against an empty profile (it gets the add-on from lab.blender.org).
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { createSetup, claudeFolder, claudeState, connectClaude, fromTheGame } from '../lib/assistantsetup.js';

let failed = 0;
const check = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failed++; };
const T = fs.mkdtempSync(path.join(os.tmpdir(), 'bsg-setup-')), F = 'claude_desktop_config.json';
const dir = (...p) => { const d = path.join(T, ...p); fs.mkdirSync(d, { recursive: true }); return d; };
const read = (d) => JSON.parse(fs.readFileSync(path.join(d, F), 'utf8'));
const entry = { command: 'C:/x/node.exe', args: ['C:/x/mcp-stdio.js'], env: { OTG_COURSES_DIR: 'C:/c', OTG_GAME_COURSES: 'C:/g' } };
const wait = (ms) => new Promise((r) => setTimeout(r, ms));
try {
  // where Claude keeps it: the folder used last
  const local = dir('Local'), roaming = dir('Roaming');
  check(claudeFolder({ local, roaming }) === '', 'no Claude: no folder');
  const old = dir('Roaming', 'Claude'), now = dir('Local', 'Claude-Data', 'claude_abc');
  fs.writeFileSync(path.join(old, 'config.json'), '{}'); fs.utimesSync(path.join(old, 'config.json'), 1e9, 1e9);
  check(claudeFolder({ local, roaming }) === old, 'the old place found');
  fs.writeFileSync(path.join(now, 'config.json'), '{}');
  check(claudeFolder({ local, roaming }) === now, 'the newer place wins');

  const d = dir('a'), put = (s) => fs.writeFileSync(path.join(d, F), s);
  const clear = () => { for (const f of fs.readdirSync(d)) fs.rmSync(path.join(d, f)); };
  check(claudeState(d, entry) === 'missing' && connectClaude(d, entry) === '' && claudeState(d, entry) === 'ready', 'no file: made');
  for (const s of ['', '{}', '\uFEFF{ }']) { clear(); put(s); connectClaude(d, entry); check(claudeState(d, entry) === 'ready', `file ${JSON.stringify(s)}`); }
  clear();
  const before = JSON.stringify({ preferences: { a: [1, 'é'] }, mcpServers: { other: { command: 'x', env: { KEY: 'k' } }, openteegolf: { command: 'n', args: ['D:\\old\\mcp-stdio.js'] } }, last: 1 });
  put(before);
  const copy = connectClaude(d, entry), j = read(d);
  check(j.preferences.a[1] === 'é' && j.last === 1 && j.mcpServers.other.env.KEY === 'k', 'everything else kept');
  check(!j.mcpServers.openteegolf && j.mcpServers.bigsplashgolf.command === entry.command, "ours in, the old name's out");
  check(fs.readFileSync(copy, 'utf8') === before, 'the old file copied');
  check(connectClaude(d, entry) === '' && fs.readdirSync(d).length === 2, 'again: nothing written');
  const moved = { ...entry, command: 'D:/y/node.exe' };
  check(claudeState(d, moved) === 'old', 'the game moved: seen');
  connectClaude(d, moved); check(claudeState(d, moved) === 'ready', 'and put right');
  for (const s of ['{ "mcpServers": {} } {}', '[]', '{"mcpServers":[]}']) {
    clear(); put(s); let said = '';
    try { connectClaude(d, entry); } catch (e) { said = e.message; }
    check(said && fs.readFileSync(path.join(d, F), 'utf8') === s && fs.readdirSync(d).length === 1, `left alone: ${s}`);
  }

  const req = (h) => fromTheGame({ headers: h });
  check(req({ host: '127.0.0.1:8099' }) && !req({ host: '127.0.0.1:8099', origin: 'https://x.com' }) && !req({ host: '127.0.0.1:8099', 'sec-fetch-site': 'cross-site' }) && !req({ host: 'evil.com:8099' }), 'only the game may ask');

  // the whole of it, waiting for the programs to be closed
  if (process.platform === 'win32') {
    let up = { claude: true, blender: true };
    const make = () => createSetup({ root: T, coursesDir: path.join(T, 'c'), gameDir: path.join(T, 'g'), test: T, processes: async () => up, log: console.log });
    const s = make();
    s.setMods(path.join(T, 'm'));
    s.start(); await wait(800);
    let st = await s.status();
    check(st.job.busy && st.job.waiting.includes('claude') && st.claude.state === 'missing' && !fs.existsSync(path.join(now, F)), `waits: ${st.job.message}`);
    up = { claude: false, blender: true }; await wait(2200); st = await s.status();
    check(st.claude.state === 'ready' && read(now).mcpServers.bigsplashgolf.env.OTG_MODS_DIR.endsWith('/m'), 'Claude closed: connected');
    if (process.argv.includes('--blender')) {
      up = { claude: false, blender: false };
      for (let i = 0; i < 100; i++) { await wait(1000); st = await s.status(); if (!st.job.busy) break; }
      st = await s.status({ fresh: true });
      check(!st.job.busy && !st.job.error && st.blender.addon && st.blender.online, `Blender ready ${JSON.stringify(st)}`);
      const t0 = Date.now(); s.start();
      for (let i = 0; i < 60; i++) { await wait(500); st = await s.status(); if (!st.job.busy) break; }
      check(!st.job.error && st.blender.addon && st.blender.online, `again: still ready (${Date.now() - t0} ms)`);
    } else { s.stop(); await wait(1700); check(!(await s.status()).job.busy, 'stopped waiting'); }
    // (Start with Claude: Claude alone, Blender open or not)
    fs.rmSync(path.join(now, F)); up = { claude: false, blender: true };
    const c = make(); c.start('claude'); await wait(1200); st = await c.status();
    check(st.claude.state === 'ready' && !st.job.busy && !st.job.error, 'Claude alone: connected, and Blender not waited for');
  }
} finally { fs.rmSync(T, { recursive: true, force: true }); }
process.exit(failed ? 1 : 0);
