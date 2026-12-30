// The commentators recorded ahead of time (lib/recorded.js, lib/commentary-recorded.js): their file written and
// read, a line put together from its clips, every line they have sayable at every number a round can throw up, and the
// usual voices when they aren't there. With a stand-in file of the test's own, and the real one too if it's here.
//   node test/recorded-test.js

import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { initVoice, voiceId, voiceList, voiceName, voiceSay } from '../lib/voice.js';
import { recordedHas, recordedPairs, recordedParts, recordedSay, squeeze, unsqueeze, writeRecorded } from '../lib/recorded.js';
import { RECORDED } from '../lib/commentary-recorded.js';
import { commentaryBank, commentaryColour, commentaryScript, commentaryTalk, distanceWords, recordedLine, recordedPhrase } from '../lib/commentary.js';

// speech packed small comes back near enough the same
const wave = Float32Array.from({ length: 24000 }, (_, i) => 0.4 * Math.sin(i / 12) * Math.sin(i / 3000));
const back = unsqueeze(squeeze(wave), wave.length);
let sig = 0, err = 0;
wave.forEach((x, i) => { sig += x * x; err += (x - back[i]) ** 2; });
assert.ok(10 * Math.log10(sig / err) > 25, 'packed speech is too noisy');

const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'otg-recorded-'));
// (the lines are written for Arthur and Walt; Grant and Pat recorded the same ones, with their own names in them)
const PAIRS = [['Arthur', 'Walt'], ['Grant', 'Pat']];
let PAIR = ['recorded:arthur', 'recorded:walt'];
const ask = (o) => commentaryScript({ round: 'r', mood: 'serious', count: 2, level: 'all', voices: PAIR, ...o });

// none there: not offered, and a round that asks for them gets the usual two and the usual lines
initVoice(tmp);
assert.deepEqual((await voiceList()).pairs, []);
let s = ask({ event: 'intro', id: 1, facts: { hole: 1, par: 4, length: 380, first: true } });
assert.equal(s.recorded, false);
assert.ok(s.lines.every((l) => l.voice === (l.who ? 'kokoro:am_puck' : 'kokoro:bm_george')));

// a stand-in: every fixed sentence, and the phrases as they were recorded
const each = (bank, f) => { for (const [key, moods] of Object.entries(bank)) moods.forEach((items, m) => items.forEach((it) => f(it, key, m))); };
const fixed = [new Set(), new Set()];
const parts = (text, w) => { for (const p of text.split(/\s*(<\w+>)\s*/)) if (p && p[0] !== '<') for (const t of p.includes('{score}') ? ['bogey', 'double bogey'].map((x) => p.replace('{score}', x)) : [p]) fixed[w].add(t); };
each(RECORDED.LEAD, (t) => parts(t, 0));
each(RECORDED.ANALYST, (t) => parts(t, 1));
each(RECORDED.TALK, (ex) => ex.forEach((t) => { const m = t.match(/^([LA])[:~!+]\s*(.*)$/); if (m) parts(m[2], m[1] === 'L' ? 0 : 1); }));
const phrases = new Set();
const run = (a, b, by = 1) => Array.from({ length: Math.floor((b - a) / by) + 1 }, (_, i) => a + i * by);
const far = [...run(33, 350), ...run(355, 700, 5)].map((n) => `${n} yards`).concat([...run(30, 320), ...run(325, 640, 5)].map((n) => `${n} metres`));
const near = ['A foot', ...run(2, 98).map((n) => `${n} feet`), '1 metre', ...run(2, 30).map((n) => `${n} metres`), ...run(1, 10).map((n) => `${n * 10} centimetres`)];
for (const d of far) for (const t of [`${d} to the pin.`, `${d} to the pin!`, `${d}.`, `${d}!`]) phrases.add(t);
for (const d of near) for (const t of [`${d} left.`, `${d} left!`, `${d}.`, `From ${d}!`]) phrases.add(t);
for (const h of run(1, 18)) for (const p of run(3, 6)) phrases.add(`Hole ${h}, par ${p}.`);
for (const n of run(2, 15)) phrases.add(`In for ${n}.`);
for (const n of ['second', 'third', 'fourth', 'fifth', 'sixth', 'seventh', 'eighth', 'ninth', 'tenth', 'eleventh', 'twelfth']) { phrases.add(`That's the ${n} today.`); phrases.add(`That's the ${n} today!`); }
const blip = Float32Array.from({ length: 480 }, (_, i) => 0.3 * Math.sin(i / 5));
const standIn = path.join(tmp, 'stand-in');
for (const [a, b] of PAIRS) {
  const [x, y] = [a.toLowerCase(), b.toLowerCase()], own = (t) => t.replace(/\bArthur\b/g, a).replace(/\bWalt\b/g, b);
  writeRecorded(path.join(standIn, 'caddie', 'recorded', `${x}-${y}.voices`), { id: `${x}-${y}`, name: `${a} and ${b}`, rate: 24000, voices: {
    [x]: { name: a, clips: [...[...fixed[0]].map((t) => [own(t), blip]), ...[...phrases].map((t) => [t, blip, 1])] },
    [y]: { name: b, clips: [...fixed[1]].map((t) => [own(t), blip]) },
  } });
}

async function check(where, [first, second], offered = 1) {
  initVoice(where);
  const v = [first.toLowerCase(), second.toLowerCase()], NAMES = [first, second];
  PAIR = v.map((x) => `recorded:${x}`);
  assert.deepEqual(recordedPairs().find((p) => p.id === v.join('-')), { id: v.join('-'), name: `${first} and ${second}`, voices: PAIR, names: NAMES });
  const list = await voiceList();
  assert.equal(list.pairs.length, offered);
  assert.ok(!list.voices.some((v) => v.id.startsWith('recorded')) && !list.engines.some((e) => e.id === 'recorded'), "they're not the caddie's to pick");
  assert.equal(voiceId(PAIR[0]), PAIR[0]);
  assert.equal(voiceId('recorded:nobody'), 'kokoro:am_michael');
  assert.equal(voiceName(PAIR[1]), second);
  const has = (w, t) => recordedHas(v[w], t);

  // every line there is, in every mood, one commentator and two, can be said - and is cut up again as it was put together
  let n = 0;
  const nums = { hole: 7, par: 4, strokes: 6, nth: 3, len: 380, total: 262, left: 4, from: 12 };
  for (const metric of [false, true]) for (const left of [0.4, 4, 25, 140]) {
    const say = (item, who, h, two) => {
      for (const score of ['bogey', 'double bogey']) {
        const got = recordedLine(item, who, { ...nums, left, metric }, { score }, h, two, has, NAMES);
        if (!got) { assert.ok(!two && /Walt/.test(item.join?.(' ') || ''), `can't be said: ${item}`); continue; }
        for (const t of Array.isArray(got) ? got : [`${who ? 'A' : 'L'}: ${got}`]) {
          assert.ok(!/[<>{}]/.test(t), t);
          assert.ok(recordedParts(v[t[0] === 'A' ? 1 : 0], t.replace(/^[LA][:~!+] /, '')), `not cut up: ${t}`);
          n++;
        }
      }
    };
    for (const h of [0, 1, 2]) {
      each(RECORDED.LEAD, (t) => say(t, 0, h, true));
      each(RECORDED.ANALYST, (t) => say(t, 1, h, true));
      each(RECORDED.TALK, (ex) => { say(ex, 0, h, true); say(ex, 0, h, false); });
    }
  }

  // every distance: said as it's shown on screen to 350 yards or 320 metres, to the nearest five beyond
  const one = (t) => has(0, t);
  for (const metric of [false, true]) for (let m = 0.05; m < 600; m += m < 31 ? 0.05 : 0.37) {
    for (const lively of [false, true]) for (const token of ['<left>', '<dist>']) {
      const t = recordedPhrase(token, { left: m, metric }, lively, one), want = distanceWords(m, metric);
      assert.ok(t, `no phrase for ${want}`);
      const v = parseInt(t, 10), w = parseInt(want, 10), most = metric ? 320 : 350;
      if (Number.isFinite(w)) assert.ok(m >= 30 && w > most ? Math.abs(v - w) <= 2.5 && v % 5 === 0 : v === w, `${want} said as ${t}`);
      assert.equal(t.replace(/^\S+ /, '').split(/[ .!]/)[0], want.replace(/^\S+ /, ''), `${want} said as ${t}`);
    }
    if (m > 80) assert.ok(recordedPhrase('<len>', { len: m, metric }, false, one));
  }
  // (nothing recorded for it: the line goes without)
  assert.equal(recordedPhrase('<hole>', { hole: 19, par: 4 }, false, one), '');
  assert.equal(recordedPhrase('<in>', { strokes: 16 }, false, one), '');
  assert.equal(recordedPhrase('<nth>', { nth: 13 }, false, one), '');

  // whole rounds: never a line that can't be said, never a name, the same words twice for the same thing asked twice
  let talk = 0, asks = 0;
  for (let round = 0; round < 60; round++) {
    const o = { round: `w${round}`, mood: ['serious', 'funny', 'mean'][round % 3], count: round % 4 === 3 ? 1 : 2, level: round % 5 === 4 ? 'highlights' : 'all', metric: round % 2 === 1, handicap: round % 36, name: round % 6 === 5 ? ['Sam', 'Jo'][round % 2] : '' };
    let id = 0;
    const heard = (event, facts) => {
      const r = ask({ ...o, id: ++id, event, facts });
      asks++;
      assert.equal(r.recorded, true);
      for (const l of r.lines) {
        assert.equal(l.voice, PAIR[l.who]);
        assert.ok(recordedParts(v[l.who], l.text), l.text);
        assert.ok(!/\b(Sam|Jo)\b/.test(l.text));
        if (o.count === 1) assert.ok(l.who === 0 && !l.text.includes(second), l.text);
        assert.ok(!PAIRS.flat().some((x) => !NAMES.includes(x) && new RegExp(`\\b${x}\\b`).test(l.text)), `someone else's name: ${l.text}`);
        if (l.who) talk++;
      }
      assert.equal(ask({ ...o, id, event, facts }).lines, r.lines);
    };
    const R = (a, b) => a + Math.random() * (b - a), P = (...a) => a[Math.floor(Math.random() * a.length)];
    for (let hole = 1; hole <= 18; hole++) {
      const par = P(3, 4, 5), length = R(100, 560);
      heard('intro', { hole, par, length, first: hole === 1 });
      let left = length;
      for (let i = 0; i < 4; i++) {
        const after = R(0.2, left);
        heard('shot', { hole, par, from: i ? P('Fairway', 'Rough', 'Bunker', 'Green') : 'Tee', finish: P('Fairway', 'Rough', 'Bunker', 'Green', 'Trees'), result: P('rest', 'rest', 'rest', 'water', 'oob', 'holed'), toPinBefore: left, toPinAfter: after, carry: left - after, total: left - after, flightSeconds: R(0, 7), tree: Math.random() < 0.2 });
        left = after;
      }
      heard('holed', { hole, par, strokes: Math.max(1, par + P(-3, -2, -1, -1, 0, 0, 0, 1, 2, 3, 12)), index: hole, fromGreen: Math.random() < 0.8, lastShot: R(0.2, 40) });
    }
  }
  assert.ok(talk > 1000);

  // the model isn't asked to write for them
  const no = () => { throw new Error('asked'); };
  assert.ok(!(await commentaryTalk({ event: 'intro', round: 'q', id: 1, count: 2, level: 'all', voices: PAIR, facts: { hole: 1, par: 4, length: 300 }, write: no })).lines);
  assert.ok(!(await commentaryColour({ event: 'holed', round: 'q', id: 2, count: 2, level: 'all', voices: PAIR, facts: { hole: 1, par: 4, strokes: 3 }, write: no })).text);
  // half a pair isn't the pair: that one's usual voice instead, and the usual lines
  s = ask({ event: 'intro', round: 'h', id: 1, voices: [PAIR[0], 'kokoro:bf_emma'], facts: { hole: 2, par: 4, length: 380 } });
  assert.ok(!s.recorded && s.lines.every((l) => l.voice === (l.who ? 'kokoro:bf_emma' : 'kokoro:bm_george')));

  // said: a WAV, its parts with a breath between; a line that isn't theirs is refused
  const text = `${[...fixed[0]].find((t) => /green\.$/.test(t))} 23 feet left.`;
  const a = await voiceSay({ text, voice: PAIR[0], trim: true });
  assert.equal(a.kept, false);
  assert.equal(fs.readFileSync(a.file).toString('latin1', 0, 4), 'RIFF');
  const [x, y] = recordedParts(v[0], text).map((t) => recordedSay(v[0], t).samples.length);
  assert.equal(recordedSay(v[0], text).samples.length, x + y + 4800);
  assert.equal((await voiceSay({ text, voice: PAIR[0], trim: true })).kept, true);
  await assert.rejects(voiceSay({ text: 'Something nobody recorded.', voice: PAIR[0] }), /isn't one of theirs/);
  console.log(`${first} and ${second}, ${path.basename(where)}: ${n} ways of saying their lines, ${asks} moments in 60 rounds: every one can be said`);
}
for (const p of PAIRS) await check(standIn, p, PAIRS.length);

// the same keys and moods as the usual lines have: nothing in a round goes without
for (const b of ['LEAD', 'ANALYST', 'TALK']) for (const [key, moods] of Object.entries(commentaryBank[b])) moods.forEach((items, m) => assert.equal(!!RECORDED[b][key]?.[m]?.length, !!items?.length, `${b}.${key} ${m}`));

// a file that's been cut short isn't offered
const half = path.join(tmp, 'half', 'caddie', 'recorded', 'arthur-walt.voices');
fs.mkdirSync(path.dirname(half), { recursive: true });
const whole = fs.readFileSync(path.join(standIn, 'caddie', 'recorded', 'arthur-walt.voices'));
fs.writeFileSync(half, whole.subarray(0, whole.length - 1000));
const log = console.log; console.log = () => {};
initVoice(path.join(tmp, 'half'));
assert.deepEqual(recordedPairs(), []);
fs.writeFileSync(half, '<html>');
assert.deepEqual(recordedPairs(), []);
console.log = log;

// the real recordings, on a computer that has them
for (const p of PAIRS) {
  const name = `${p.join('-').toLowerCase()}.voices`, real = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', 'data', 'caddie', 'recorded', name);
  if (!fs.existsSync(real)) { console.log(`(${p.join(' and ')}'s real recordings aren't on this computer: only the stand-in was tried)`); continue; }
  // (linked to, not used where it is: what's said is written beside it)
  const home = path.join(tmp, `real ${name}`), at = path.join(home, 'caddie', 'recorded', name);
  fs.mkdirSync(path.dirname(at), { recursive: true });
  try { fs.linkSync(real, at); } catch { fs.copyFileSync(real, at); }
  await check(home, p);
}

fs.rmSync(tmp, { recursive: true, force: true });
console.log('recorded voices: all good');
