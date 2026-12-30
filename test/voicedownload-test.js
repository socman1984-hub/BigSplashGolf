// The recorded commentators' download (lib/recorded.js): whole, carried on after a cut, refused when it isn't what it
// should be, stopped, and what a player's told when it can't be had. With a server and a small file of the test's own.
//   node test/voicedownload-test.js

import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import http from 'node:http';
import os from 'node:os';
import path from 'node:path';
import { OFFERED, initRecorded, recordedGet, recordedOffers, recordedOver, recordedPairs, recordedStop, writeRecorded } from '../lib/recorded.js';

const log = console.log;
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'otg-voicedl-'));
const src = path.join(tmp, 'src.voices');
const noise = Float32Array.from({ length: 400000 }, (_, i) => 0.3 * Math.sin(i / 7));
writeRecorded(src, { id: 'grant-pat', name: 'Grant and Pat', rate: 24000, voices: { grant: { name: 'Grant', clips: [['Fairway.', noise]] }, pat: { name: 'Pat', clips: [['Lovely.', noise]] } } });
const good = fs.readFileSync(src);
// (what's really offered: an address, a size and a checksum that could be right)
for (const o of OFFERED) assert.ok(/^https:\/\/github\.com\/socman1984-hub\/BigSplashGolf\/releases\/download\/voices-\d+\/[\w-]+\.voices$/.test(o.url) && o.size > 1e6 && /^[0-9a-f]{64}$/.test(o.sha256));
const real = path.join(import.meta.dirname, '..', 'data', 'caddie', 'recorded', 'grant-pat.voices');
if (fs.existsSync(real)) {
  const b = fs.readFileSync(real);
  assert.equal(b.length, OFFERED[0].size);
  assert.equal(crypto.createHash('sha256').update(b).digest('hex'), OFFERED[0].sha256);
}
Object.assign(OFFERED[0], { size: good.length, sha256: crypto.createHash('sha256').update(good).digest('hex') });

let how = 'good', asked = [];
const server = http.createServer((req, res) => {
  const from = Number(/bytes=(\d+)-/.exec(req.headers.range || '')?.[1] || 0);
  asked.push(from);
  if (how === 'gone') { res.writeHead(404); res.end('Not Found'); return; }
  if (how === 'busy') { res.writeHead(503); res.end(); return; }
  if (how === 'page') { res.writeHead(200); res.end('<html>Sign in to this network</html>'); return; }
  const body = how === 'wrong' ? Buffer.concat([good.subarray(0, 100), Buffer.alloc(good.length - 100, 7)]) : how === 'long' ? Buffer.concat([good, good]) : good;
  if (how === 'slow') { res.writeHead(200); res.write(body.subarray(0, 1000)); return; }
  const whole = how === 'cut-norange';
  res.writeHead(from && !whole ? 206 : 200);
  const part = body.subarray(whole ? 0 : from);
  // (the line drops a third of the way through, twice)
  if (how.startsWith('cut') && asked.length < 3) { res.write(part.subarray(0, good.length / 3 | 0), () => setTimeout(() => res.destroy(), 30)); return; }
  res.end(part);
});
await new Promise((done) => server.listen(0, '127.0.0.1', done));
process.env.OTG_VOICES_URL = `http://127.0.0.1:${server.address().port}`;

let n = 0;
const fresh = () => { const d = path.join(tmp, `d${n++}`); initRecorded(d); asked = []; return path.join(d, 'recorded'); };
const left = (d) => { try { return fs.readdirSync(d).sort(); } catch { return []; } };
const offer = () => recordedOffers()[0];
const go = async () => { recordedGet('grant-pat', { wait: 10 }); assert.equal(offer().state, 'run'); await recordedOver('grant-pat'); };
console.log = () => {};
try {
  let d = fresh();
  assert.deepEqual(recordedOffers(), [{ id: 'grant-pat', name: 'Grant and Pat', mb: 0, state: 'idle', frac: 0, message: '' }]);
  assert.throws(() => recordedGet('../../nobody'), /No such voices/);

  // all of it, first time: there to choose, and no longer offered
  await go();
  assert.deepEqual([recordedOffers(), left(d), recordedPairs()[0].names], [[], ['grant-pat.voices'], ['Grant', 'Pat']]);
  recordedGet('grant-pat');
  assert.equal(asked.length, 1);

  // cut off twice: carried on from where it was - or from the start, from a server that can't
  for (how of ['cut', 'cut-norange']) {
    d = fresh();
    await go();
    assert.equal(asked.length, 3);
    assert.ok(asked[1] > 0 && asked[2] > 0, String(asked));
    assert.deepEqual(fs.readFileSync(path.join(d, 'grant-pat.voices')), good);
    assert.equal(recordedPairs().length, 1);
  }

  // what isn't the voices is never kept or offered as them
  for (const [h, says, tries] of [['wrong', /wasn't the voices/, 1], ['long', /wasn't the voices/, 1], ['gone', /aren't there to download/, 1], ['busy', /answered 503/, 4], ['page', /signed in to it/, 1]]) {
    how = h;
    d = fresh();
    await go();
    const o = offer();
    assert.equal(o.state, 'failed', h);
    assert.match(o.message, says, h);
    assert.equal(asked.length, tries, h);
    assert.ok(!left(d).includes('grant-pat.voices') && !recordedPairs().length, h);
    // (and pressed again once it's right, it works - whatever was left behind)
    how = 'good';
    await go();
    assert.deepEqual([recordedOffers(), left(d)], [[], ['grant-pat.voices']], h);
  }

  // stopped part way: nothing left, and offered as before
  how = 'slow';
  d = fresh();
  recordedGet('grant-pat', { wait: 10 });
  const over = recordedOver('grant-pat');
  for (let i = 0; i < 200 && !(offer().frac > 0); i++) await new Promise((done) => setTimeout(done, 10));
  assert.ok(offer().frac > 0);
  recordedStop('grant-pat');
  await over;
  assert.deepEqual([offer().state, left(d)], ['idle', []]);
} finally { console.log = log; }

server.closeAllConnections();
server.close();
fs.rmSync(tmp, { recursive: true, force: true });
console.log('voicedownload-test: passed');
