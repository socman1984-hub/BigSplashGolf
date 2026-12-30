// Getting a course ready for the game when browsers fail (lib/helper.js): the next browser is
// tried, then a window; what worked is kept; the log says why. The browsers here are small node
// scripts, each behaving one way: hang, crash, open (the page opens and stops), work.
import { spawn } from 'node:child_process';
import http from 'node:http';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'otg-export-test-'));
process.env.OTG_DATA_DIR = dir;
const { hooks, exportWays, startExport, exportCourse, progress, cancelExport, jobState } = await import('../lib/helper.js');

let failed = 0;
const check = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failed++; };

const edge = path.join(dir, 'msedge.exe'), chrome = path.join(dir, 'chrome.exe'), kept = path.join(dir, 'export-browser.json');
fs.writeFileSync(edge, ''); fs.writeFileSync(chrome, '');
const show = (ways) => ways.map((w) => `${path.basename(w.exe, '.exe')}${w.visible ? '+' : ''}`).join(' ');
check(show(exportWays([edge, path.join(dir, 'x', 'msedge.exe'), chrome])) === 'msedge chrome msedge+', 'each browser hidden, then a window');
check(show(exportWays([edge])) === 'msedge msedge+', 'one browser only');
check(show(exportWays([edge, chrome], { exe: edge, visible: true })) === 'msedge+ msedge chrome', 'what worked last time goes first');
check(show(exportWays([edge, chrome], null, true)) === 'msedge+' && exportWays([]).length === 0, 'a window asked for; no browser at all');

const server = http.createServer((req, res) => {
  let b = '';
  req.on('data', (d) => { b += d; }).on('end', () => { progress(JSON.parse(b)); res.end('{}'); });
}).listen(0, '127.0.0.1');
await new Promise((r) => server.once('listening', r));
const port = server.address().port;

const PAGE = `
const [mode, url] = process.argv.slice(1), u = new URL(url);
const tell = (state) => fetch('http://127.0.0.1:' + u.port, { method: 'POST', body: JSON.stringify({ course: u.searchParams.get('export'), attempt: u.searchParams.get('try'), state, frac: 0.5, msg: state }) });
console.error('[1:2:1229/120000.1:ERROR:gpu.cc(1)] the graphics card said no');
if (mode === 'crash') setTimeout(() => process.exit(9), 100);
else if (mode !== 'hang') { await tell('open'); if (mode !== 'open') { await tell('run'); if (mode === 'work') await tell('done'); } }
setTimeout(() => {}, 60000);`;
let modes = {}, used = [];
hooks.browsers = [edge, chrome];
hooks.limits = { max: 60000, quiet: 3000, first: 1200, opened: 1800, closed: 300, check: 50 };
hooks.spawn = (exe, args, o) => {
  const w = show([{ exe, visible: !args.includes('--headless=new') }]);
  used.push(w);
  return spawn(process.execPath, ['--input-type=module', '-e', PAGE, modes[w], args.at(-1)], o);
};
const run = async (m) => {
  modes = m; used = [];
  const lines = [], log = console.log;
  console.log = (l) => lines.push(l);
  const err = await exportCourse('Test', port).then(() => null, (e) => e.message);
  console.log = log;
  return { err, used: used.join(' '), log: lines.join('\n') };
};

let r = await run({ msedge: 'work' });
check(!r.err && r.used === 'msedge' && !fs.existsSync(kept), 'the first one works: nothing else tried or kept');
r = await run({ msedge: 'hang', chrome: 'work' });
check(!r.err && r.used === 'msedge chrome', 'one that never answers: the other browser');
check(/never opened; the browser was still running/.test(r.log) && /graphics card said no/.test(r.log), 'the log says why, with what the browser wrote');
r = await run({ chrome: 'work' });
check(!r.err && r.used === 'chrome', 'the next course starts with the one that worked');
fs.rmSync(kept);
r = await run({ msedge: 'crash', chrome: 'open', 'msedge+': 'work' });
check(!r.err && r.used === 'msedge chrome msedge+', 'a crash, then a page that stops: a window');
check(/closed after \d+ s \(code 9\)/.test(r.log) && /The page had opened/.test(r.log), 'the log tells the two apart');
const w = JSON.parse(fs.readFileSync(kept, 'utf8'));
check(w.visible === true, 'the window is kept');
fs.writeFileSync(kept, JSON.stringify({ ...w, at: Date.now() - 15 * 24 * 3600e3 }));
r = await run({ msedge: 'work' });
check(!r.err && r.used === 'msedge' && !fs.existsSync(kept), 'after two weeks the hidden one is tried again, and what was kept goes');
r = await run({ msedge: 'stop', chrome: 'work' });
check(!r.err && r.used === 'msedge chrome', 'one that stops half-way: the other browser');
fs.rmSync(kept);
r = await run({ msedge: 'hang', chrome: 'hang', 'msedge+': 'crash' });
check(/window getting it ready closed/.test(r.err) && r.used === 'msedge chrome msedge+', 'nothing works: it says so, and stops');

modes = { msedge: 'hang' }; used = [];
startExport('Test', port);
progress({ course: 'Test', attempt: '7', state: 'done' });
check(jobState().state === 'start', 'a report from a browser given up on is left out');
cancelExport();
await new Promise((res) => setTimeout(res, 1800));
check(jobState().msg === 'Cancelled' && used.length === 1, 'cancelled: no other browser is tried');

server.close();
await new Promise((res) => setTimeout(res, 1500));
fs.rmSync(dir, { recursive: true, force: true });
process.exit(failed ? 1 : 0);
