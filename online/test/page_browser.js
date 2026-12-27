// The My golf page in a real browser (Edge or Chrome, out of sight), against a server on this PC with a made-up
// account: node online/test/page_browser.js [server] [folder for pictures]. It signs in as a player would at a
// phone's, a tablet's and a computer's size, all at once, looks at every view, plays a shot again, and checks
// what was sent, what was kept, and that nothing broke the page's own security rules.
import { spawn } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { serveSite, madeUpAccount, newCode } from './page_site.js';

const server = process.argv[2] ?? 'http://127.0.0.1:8791', shots = process.argv[3];
const exe = [process.env.BROWSER, 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe', 'C:/Program Files/Google/Chrome/Application/chrome.exe', '/usr/bin/google-chrome', '/usr/bin/chromium'].find(p => p && existsSync(p));
const wait = ms => new Promise(r => setTimeout(r, ms));
let bad = 0;
const check = (what, ok, why = '') => { console.log(`${ok ? 'PASS' : 'FAIL'} ${what}`, ok ? '' : why); if (!ok) bad++; };

const site = await serveSite(server), [full, empty] = await Promise.all([madeUpAccount(server), madeUpAccount(server, { rounds: false })]);
if (shots) mkdirSync(shots, { recursive: true });
const profile = mkdtempSync(join(tmpdir(), 'bsg-page-'));
const browser = spawn(exe, ['--headless=new', '--remote-debugging-port=0', `--user-data-dir=${profile}`, '--no-first-run', '--disable-extensions', '--hide-scrollbars', 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
const address = await new Promise((ok, no) => { let s = ''; browser.stderr.on('data', d => { s += d; const m = /ws:\/\/\S+/.exec(s); if (m) ok(m[0]); }); browser.on('exit', () => no(new Error(s))); });
const ws = new WebSocket(address);
await new Promise(r => { ws.onopen = r; });
let id = 0;
const waiting = new Map(), hears = new Map();
ws.onmessage = e => { const m = JSON.parse(e.data); if (m.id) { const [ok, no] = waiting.get(m.id); waiting.delete(m.id); m.error ? no(new Error(m.error.message)) : ok(m.result); } else hears.get(m.sessionId)?.(m); };
const send = (method, params = {}, sessionId) => new Promise((ok, no) => { waiting.set(++id, [ok, no]); ws.send(JSON.stringify({ id, method, params, sessionId })); });

async function tab(name, width, height, mobile) {
  const { browserContextId } = await send('Target.createBrowserContext');
  const { targetId } = await send('Target.createTarget', { url: 'about:blank', browserContextId });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  const S = (m, p) => send(m, p, sessionId), sent = [], wrong = [];
  hears.set(sessionId, m => {
    if (m.method === 'Network.requestWillBeSent') sent.push({ method: m.params.request.method, url: m.params.request.url, headers: m.params.request.headers, body: m.params.request.postData ?? '' });
    if (m.method === 'Network.requestWillBeSentExtraInfo') sent.push({ method: '', url: '', headers: m.params.headers, body: '' });
    if (m.method === 'Runtime.exceptionThrown') wrong.push(m.params.exceptionDetails.exception?.description ?? m.params.exceptionDetails.text);
    if (m.method === 'Log.entryAdded' && m.params.entry.level === 'error') wrong.push(m.params.entry.text);
    if (m.method === 'Page.javascriptDialogOpening') wrong.push('a dialog opened');
  });
  for (const d of ['Page', 'Network', 'Runtime', 'Log']) await S(`${d}.enable`);
  await S('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: 1, mobile });
  const run = async (code) => { const r = await S('Runtime.evaluate', { expression: code, awaitPromise: true, returnByValue: true }); if (r.exceptionDetails) throw new Error(r.exceptionDetails.exception?.description); return r.result.value; };
  const until = async (code, what) => { for (let i = 0; i < 150; i++) { if (await run(code)) return; await wait(100); } throw new Error(`${name}: waited for ${what}`); };
  const photo = async (as) => {
    await wait(250);
    const over = await run('document.documentElement.scrollWidth - innerWidth');
    check(`${name}: ${as} fits across`, over <= 0, over);
    if (!shots) return;
    const { data } = await S('Page.captureScreenshot', { captureBeyondViewport: true, clip: { x: 0, y: 0, width, height: Math.min(5000, await run('document.documentElement.scrollHeight')), scale: 1 } });
    writeFileSync(join(shots, `${name}-${as}.png`), Buffer.from(data, 'base64'));
  };
  const load = async () => { await S('Page.navigate', { url: `${site.url}/my-golf.html` }); await until("document.readyState === 'complete' && !document.querySelector('#fields')?.disabled", 'the page'); };
  const type = async (code) => { await run("document.querySelector('#code').value = ''; document.querySelector('#code').focus()"); await S('Input.insertText', { text: code }); await run("document.querySelector('#enter').click()"); };
  const said = () => run("document.querySelector('#said').hidden ? '' : document.querySelector('#said').textContent");
  const pick = (label, value) => run(`(() => { const s = [...document.querySelectorAll('.pick')].find(l => l.firstChild.textContent === ${JSON.stringify(label)}).lastChild; s.value = ${JSON.stringify(value)}; s.dispatchEvent(new Event('change')); })()`);
  return { name, S, run, until, photo, load, type, said, pick, sent, wrong };
}

async function look(name, width, height, mobile) {
  const t = await tab(name, width, height, mobile), { run, until, photo, pick } = t;
  await t.load();
  await photo('front');
  check(`${name}: the experimental warning is above the code, and in view`, await run("(() => { const w = document.querySelector('.front .tip'), r = w.getBoundingClientRect(), at = document.elementFromPoint(r.left + 30, r.top + 20); return /experimental/.test(w.textContent) && r.bottom <= document.querySelector('#front form').getBoundingClientRect().top + (innerWidth >= 1000 ? 9999 : 0) && w.contains(at); })()"));
  await t.type(full.code.match(/.{5}/g).join('-').toLowerCase());
  await until("!document.querySelector('#golf').hidden && document.querySelector('.tiles')", 'the numbers');
  await wait(300);
  check(`${name}: charts and numbers show`, await run("document.querySelectorAll('.chart svg').length === 5 && !/NaN|undefined|null|Infinity/.test(document.querySelector('#golf').textContent)"));
  await photo('overview');
  await pick('Show', 'rounds'); await photo('rounds');
  await pick('Show', 'clubs'); await photo('clubs');
  await pick('Show', 'games'); await photo('games');
  await pick('Show', 'rounds');
  // (two played it: the one with the harmful name shows as plain words)
  await run("[...document.querySelectorAll('.rounds a')].at(-1).click()");
  await until("document.querySelector('.map .on-green') && document.querySelector('.map .on-water')", 'the course on the map');
  check(`${name}: a name is only ever words`, await run("document.querySelector('#golf').textContent.includes('Sam') && !document.querySelector('#golf img')"));
  await photo('round');
  const still = await run("document.querySelectorAll('.map .air').length");
  await run("[...document.querySelectorAll('.play button')].find(b => b.textContent === 'Play the hole').click()");
  await until("document.querySelector('.map .ball')", 'the ball');
  const at = () => run("document.querySelector('.map .ball')?.getAttribute('cy')"), a = await at();
  await wait(500);
  check(`${name}: the ball flies`, a !== await at());
  if (shots) { const top = await run("document.querySelector('.map').getBoundingClientRect().top + scrollY - 20"); const { data } = await t.S('Page.captureScreenshot', { captureBeyondViewport: true, clip: { x: 0, y: top, width, height: Math.min(900, height), scale: 1 } }); writeFileSync(join(shots, `${name}-playing.png`), Buffer.from(data, 'base64')); }
  await run("[...document.querySelectorAll('.play button')].find(b => b.textContent === 'Stop').click()");
  check(`${name}: stopped, the hole is whole again`, await run("document.querySelectorAll('.map .air').length") === still && !(await run("!!document.querySelector('.map .ball')")));
  // reloaded in this tab: still in. Signed out: nothing left
  check(`${name}: the code itself isn't kept`, !(await run('JSON.stringify([{ ...sessionStorage }, { ...localStorage }, location.href, document.cookie])')).includes(full.code) && await run('localStorage.length === 0'));
  await t.load();
  await until("!document.querySelector('#golf').hidden", 'being in after a reload');
  await run("[...document.querySelectorAll('button')].find(b => b.textContent === 'Sign out').click()");
  check(`${name}: signed out, nothing is left`, await run("sessionStorage.length === 0 && localStorage.length === 0 && document.querySelector('#golf').textContent === '' && document.querySelector('#code').value === ''"));
  return t;
}

async function troubles() {
  const t = await tab('troubles', 390, 844, true);
  await t.load();
  await t.type('ABCDE');
  check('a short code: says so, and asks nobody', /20 letters/.test(await t.said()) && !t.sent.some(q => q.url.startsWith(server)));
  await t.type(newCode());
  await t.until("!document.querySelector('#said').hidden && /doesn’t work/.test(document.querySelector('#said').textContent)", 'a wrong code');
  await t.photo('wrong');
  const n = t.wrong.length;
  await t.S('Network.emulateNetworkConditions', { offline: true, latency: 0, downloadThroughput: -1, uploadThroughput: -1 });
  await t.type(empty.code);
  await t.until("/Couldn’t reach/.test(document.querySelector('#said').textContent)", 'no connection');
  await t.S('Network.emulateNetworkConditions', { offline: false, latency: 0, downloadThroughput: -1, uploadThroughput: -1 });
  await t.run("document.querySelector('#stay').click()");
  await t.type(empty.code);
  await t.until("/No rounds yet/.test(document.querySelector('#golf').textContent)", 'an empty backup');
  await t.photo('empty');
  check('ticked to stay: kept on the device, without the code', await t.run('localStorage.length === 1 && sessionStorage.length === 0') && !(await t.run('JSON.stringify({ ...localStorage })')).includes(empty.code));
  t.wrong.splice(0, Math.max(n, t.wrong.length));   // (the refusals above are errors to a browser)
  return t;
}

try {
  const tabs = await Promise.all([look('phone', 375, 812, true), look('tablet', 820, 1180, true), look('desktop', 1360, 850, false), troubles()]);
  const sent = tabs.flatMap(t => t.sent), out = sent.filter(q => q.url && !q.url.startsWith(site.url) && !q.url.startsWith('data:'));
  check('only the backup server was asked', out.length > 0 && out.every(q => q.url.startsWith(`${server}/v1/`)), [...new Set(out.map(q => q.url))]);
  check('it was only ever asked to read', out.every(q => ['GET', 'OPTIONS'].includes(q.method) && !q.body));
  const all = JSON.stringify(sent), low = all.toLowerCase();
  check('no code, key, name or course went out', ![...full.words, ...empty.words.slice(0, 2)].some(w => low.includes(w.toLowerCase())));
  check('the token did (so the check can see)', all.includes(full.token));
  const wrong = tabs.flatMap(t => t.wrong.map(w => `${t.name}: ${w}`));
  check('no errors, and none of the security rules broken', !wrong.length, wrong);
} catch (e) { check('ran to the end', false, e); }
await send('Browser.close').catch(() => {});
site.stop();
await wait(500);
try { rmSync(profile, { recursive: true, force: true, maxRetries: 5 }); } catch { /* the browser is slow to let go */ }
console.log(bad ? `${bad} FAILED` : 'ALL PASSED');
process.exit(bad ? 1 : 0);
