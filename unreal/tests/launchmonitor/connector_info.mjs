// Checks what a connector that asks for more is told (docs/connectors.md) in the real game: this connects to
// the OpenConnect port as one would, hits the shots itself, and a second connector that asks for nothing
// must be sent just what it always was.
//
//   node unreal/tests/launchmonitor/connector_info.mjs [round|last|lost|range ...] [-course=<id>]
//   (the editor target built; the course in Documents/OpenTeeGolf/Courses. Each run has its own port and
//   folder, so they can go at the same time, one command each)
//
// The game keeps its files in Saved_ConnTest_<name>, not the player's own; what each connector received is
// written there too.

import { spawn } from 'node:child_process';
import fs from 'node:fs';
import net from 'node:net';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const PROJECT_DIR = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../OpenTeeGolf');
const EDITOR = process.env.UE_EDITOR_CMD || 'C:\\Program Files\\Epic Games\\UE_5.8\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe';
const COURSE = process.argv.find((a) => a.startsWith('-course='))?.slice(8) || 'Majestic_Springs_Golf_Club';
const RUNS = ['round', 'last', 'lost', 'range'];
const named = process.argv.slice(2).filter((a) => !a.startsWith('-'));
if (named.some((n) => !RUNS.includes(n))) { console.log(`Runs: ${RUNS.join(', ')}`); process.exit(2); }
const wanted = (n) => !named.length || named.includes(n);

const failures = [];
const check = (ok, what) => { console.log(`  ${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failures.push(what); };
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const freePort = () => new Promise((r) => { const s = net.createServer(); s.listen(0, '127.0.0.1', () => { const { port } = s.address(); s.close(() => r(port)); }); });
// (metres between two positions)
const metres = (a, b) => Math.hypot((a.Latitude - b.Latitude) * 111132.92, (a.Longitude - b.Longitude) * 111412.84 * Math.cos(a.Latitude * Math.PI / 180));

// A connector: got is every message, in order
async function connector(port, stop) {
  while (!stop()) {
    const sock = await new Promise((r) => { const s = net.connect(port, '127.0.0.1', () => r(s)); s.on('error', () => r(null)); });
    if (!sock) { await sleep(300); continue; }
    const got = [];
    let buf = '';
    sock.setEncoding('utf8');
    sock.on('error', () => {});
    sock.on('data', (d) => {
      buf += d;
      for (let depth = 0, start = 0, str = false, i = 0; i < buf.length; i++) {
        const c = buf[i];
        if (str) { if (c === '\\') i++; else if (c === '"') str = false; continue; }
        if (c === '"') str = true;
        else if (c === '{') { if (depth++ === 0) start = i; }
        else if (c === '}' && --depth === 0) { got.push(JSON.parse(buf.slice(start, i + 1))); buf = buf.slice(i + 1); i = -1; }
      }
    });
    return { got, send: (o) => sock.write(JSON.stringify(o)) };
  }
  return null;
}

// The game run, and act(me, plain, next) with it: next waits for a message (from the one after the last it found)
async function play(name, args, setup, seconds, act) {
  const saved = path.join(PROJECT_DIR, `Saved_ConnTest_${name}`), own = path.join(saved, 'OpenTeeGolf'), port = await freePort();
  fs.mkdirSync(own, { recursive: true });
  const colour = { r: 1, g: 0, b: 0, a: 1 };
  fs.writeFileSync(path.join(own, 'players.json'), JSON.stringify({ players: [
    { id: 'testAnn', name: 'Ann "Ace" Ø', colour, handicap: 0, bLeftHanded: true, tee: '', rounds: [] },
    { id: 'testBob', name: 'Bob', colour, handicap: 0, bLeftHanded: false, tee: '', rounds: [] }] }));
  fs.writeFileSync(path.join(own, 'setup.json'), JSON.stringify({ courseId: COURSE, tee: 'White', pin: 'Saturday', startHole: 1, holes: 18, format: 'stroke',
    picked: ['testAnn', 'testBob'], teams: {}, weather: 'calm', windMph: 0, windDir: '0', ...setup }));
  const game = spawn(EDITOR, [path.join(PROJECT_DIR, 'OpenTeeGolf.uproject'), '-game', '-nullrhi', '-nosound', '-unattended', '-nocrashreports', '-nosplash', '-noscenery',
    '-lm=fsgolf', '-addons=none', `-ocport=${port}`, `-saveddirsuffix=ConnTest_${name}`, `-abslog=${path.join(saved, `${name}.log`)}`, ...args], { windowsHide: true, stdio: 'ignore' });
  let gone = false;
  game.on('exit', () => { gone = true; });
  const until = Date.now() + seconds * 1000, over = () => gone || Date.now() > until;
  const plain = await connector(port, over), me = plain && await connector(port, over);
  if (!me) { check(false, `${name}: connected`); game.kill(); return; }
  let at = 0;
  const next = async (what, test, wait = 60) => {
    for (const end = Date.now() + wait * 1000; !over() && Date.now() < end; await sleep(100))
      for (; at < me.got.length; at++) if (test(me.got[at])) return me.got[at++];
    check(false, `waited for ${what}`);
    return null;
  };
  let no = 16;
  const shot = (Speed, VLA, HLA = 0) => {
    me.send({ DeviceID: 'Test', Units: 'Yards', ShotNumber: ++no, APIversion: '1', BallData: { Speed, VLA, HLA, TotalSpin: 3000, SpinAxis: 0 }, ShotDataOptions: { ContainsBallData: true } });
    return no;
  };
  try { await act({ me, plain, next, shot }); } finally {
    game.kill();
    fs.writeFileSync(path.join(saved, `${name}.jsonl`), me.got.map((m) => JSON.stringify(m)).join('\n'));
  }
  check(plain.got.length > 0 && plain.got.every((m) => m.Code === 200 || (m.Code === 201 && Object.keys(m).join() === 'Code,Message,Player' && Object.keys(m.Player).join() === 'Handed,Club,DistanceToTarget')),
    `a connector that didn't ask gets only the usual 201 (${plain.got.length} messages)`);
}
const ask = (me) => me.send({ DeviceID: 'Test', APIversion: '1', ExtendedInfo: true, ShotDataOptions: { ContainsBallData: false, IsHeartBeat: true, LaunchMonitorIsReady: true } });
const info = (m) => m.Code === 201 && 'RoundId' in m, result = (m) => m.Code === 203;

if (wanted('round')) {
  console.log('A round for two');
  // (the mulligan and the aim well after both have hit; then left)
  await play('round', [`-course=${COURSE}`, '-roundexec=75:OTG.Round.Mulligan|85:OTG.Round.Aim 10|95:OTG.Round.Quit'], {}, 600, async ({ me, next, shot }) => {
    ask(me);
    check(!!await next('the answer to asking', (m) => m.Code === 201), 'answered with a 201 at once');
    const a = await next('the first tee', info, 400);
    if (!a) return;
    console.log(`  ${JSON.stringify(a)}`);
    check(a.HoleNumber === 1 && a.StrokeNumber === 1 && a.Player.Surface === 'Tee' && a.TeeId === 'White' && a.CourseId === COURSE && /^\d{8}-\d{6}$/.test(a.RoundId), 'hole 1, stroke 1, on the White tee');
    const yd = metres(a.BallPosition, a.PinPosition) / 0.9144;
    check(Math.abs(yd - a.Player.DistanceToTarget) < 1, `ball to pin by the positions ${yd.toFixed(1)} yd, DistanceToTarget ${a.Player.DistanceToTarget}`);
    const pj = JSON.parse(fs.readFileSync(path.join(os.homedir(), 'Documents/OpenTeeGolf/Courses', COURSE, 'play.json'), 'utf8'));
    check(metres(a.BallPosition, { Latitude: pj.lat, Longitude: pj.lon }) < 3000 && Math.abs(a.BallPosition.ElevationMeters - pj.altitudeM) < 200, `on the course, ${a.BallPosition.ElevationMeters} m up`);
    const src = path.join(os.homedir(), 'Documents/OpenTeeGolf/CourseSources', COURSE, `${COURSE}.real.json`);
    if (fs.existsSync(src)) {
      // (the course builder's own way from the course's metres to the earth)
      const { geo } = JSON.parse(fs.readFileSync(src, 'utf8')), pin = pj.holes.find((h) => h.number === 1).pins.Saturday;
      const real = { Latitude: geo.lat[0] + geo.lat[1] * pin.x + geo.lat[2] * pin.z, Longitude: geo.lon[0] + geo.lon[1] * pin.x + geo.lon[2] * pin.z };
      check(metres(real, a.PinPosition) < 0.05, `the pin where the course builder has it (${(metres(real, a.PinPosition) * 100).toFixed(1)} cm off)`);
    }
    check(Number.isFinite(a.LieUpDownDeg) && Number.isFinite(a.LieLeftRightDeg) && !!a.TargetPosition, `lie ${a.LieUpDownDeg} up, ${a.LieLeftRightDeg} across`);
    check((a.Player.Handed === 'LH') === (a.Player.PlayerId === 'testAnn'), `${a.Player.DisplayName} (${a.Player.PlayerId}), ${a.Player.Handed}`);
    await sleep(1500);
    const n1 = shot(120, 14), r1 = await next('the first result', result);
    console.log(`  ${JSON.stringify(r1)}`);
    check(r1?.ShotNumber === n1 && r1.RoundId === a.RoundId && r1.PlayerId === a.Player.PlayerId && r1.HoleNumber === 1 && r1.HoleStrokes === 1 + r1.PenaltyStrokes && !r1.HoleComplete && !r1.Holed, 'the result is that shot\'s');
    check(metres(r1.EndPosition, a.BallPosition) > 100, `it went ${(metres(r1.EndPosition, a.BallPosition) / 0.9144).toFixed(0)} yd, onto the ${r1.EndSurface}`);
    const b = await next('the second player', info);
    check(b?.Player.PlayerId !== a.Player.PlayerId && b.StrokeNumber === 1 && b.RoundId === a.RoundId, `then ${b?.Player.DisplayName}`);
    await sleep(1500);
    const n2 = shot(170, 20, -60), r2 = await next('the second result', result);
    console.log(`  ${JSON.stringify(r2)}`);
    const lost = ['OutOfBounds', 'Water'].includes(r2?.EndSurface);
    check(r2?.ShotNumber === n2 && r2.PenaltyStrokes === (lost ? 1 : 0) && r2.HoleStrokes === 1 + r2.PenaltyStrokes, `far left: ${r2?.EndSurface}, ${r2?.PenaltyStrokes} penalty`);
    const m = await next('the mulligan', (x) => info(x) && x.Player.PlayerId === b.Player.PlayerId && x.StrokeNumber === 1, 90);
    check(m && metres(m.BallPosition, b.BallPosition) < 0.01, 'a mulligan: told the same stroke again, from the same spot');
    const t = await next('the aim turned', info, 30);
    check(t && t.StrokeNumber === 1 && metres(t.TargetPosition, m.TargetPosition) > 5 && metres(t.PinPosition, m.PinPosition) < 0.01, 'the aim turned: only the target moves');
    const q = await next('leaving the round', (x) => x.Code === 201 && !('RoundId' in x), 60);
    check(!!q, 'left the round: a 201 without one');
  });
}

if (wanted('last')) {
  console.log('The last hole, with auto-putt');
  await play('last', [`-course=${COURSE}`, '-roundexec=4:OTG.Round.Drop 35'], { startHole: 18, picked: ['testBob'], bAutoPutt: true, autoPuttFt: 10 }, 600, async ({ me, next, shot }) => {
    ask(me);
    let i = await next('35 yards out', (m) => info(m) && m.Player.DistanceToTarget < 40, 400), r = null;
    if (!i) return;
    let strokes = i.StrokeNumber - 1;
    for (let k = 0; k < 12 && i; k++) {
      check(i.StrokeNumber === strokes + 1, `stroke ${i.StrokeNumber} from the ${i.Player.Surface}, ${i.Player.DistanceToTarget.toFixed(1)} yd`);
      await sleep(1000);
      // (a chip that far, or a putt)
      const d = i.Player.DistanceToTarget, n = i.Player.Surface === 'Green' ? shot(Math.max(3, 3 + d * 0.5), 1) : shot(Math.max(12, 12 + d * 0.7), 32);
      r = await next('the result', result);
      if (!r) return;
      strokes = r.HoleStrokes;
      check(r.ShotNumber === n && r.HoleStrokes === i.StrokeNumber + r.PenaltyStrokes + r.PuttsAdded, `${r.EndSurface}: ${r.HoleStrokes} strokes, ${r.PuttsAdded} added`);
      if (r.HoleComplete) break;
      i = await next('the next stroke', info);
    }
    console.log(`  ${JSON.stringify(r)}`);
    check(r?.HoleComplete && r.EndSurface === 'Green' && (r.Holed ? r.PuttsAdded === 0 : r.PuttsAdded >= 1), 'the hole ends, auto-putt\'s putts in the score');
    // (the game's own score for it)
    await sleep(4000);
    const log = fs.readFileSync(path.join(PROJECT_DIR, 'Saved_ConnTest_last/last.log'), 'utf8').match(/Hole 18: (\d+) \(/);
    check(+log?.[1] === r?.HoleStrokes, `the game scored it ${log?.[1]}`);
  });
}

if (wanted('lost')) {
  console.log('A drive hit backwards, off the course');
  await play('lost', [`-course=${COURSE}`, '-roundexec=3:OTG.Round.Aim 180|45:OTG.Round.Penalty 1'], { startHole: 15, picked: ['testBob'] }, 600, async ({ me, next, shot }) => {
    ask(me);
    const a = await next('the first tee', info, 400);
    if (!a) return;
    const b = await next('the aim turned', (m) => info(m) && metres(m.TargetPosition, a.TargetPosition) > 100, 30);
    await sleep(1000);
    shot(200, 38);   // (high: over what stands behind the tee)
    const r = await next('the result', result);
    console.log(`  ${JSON.stringify(r)}`);
    check(['OutOfBounds', 'Water'].includes(r?.EndSurface) && r.PenaltyStrokes === 1 && r.HoleStrokes === 2 && !r.HoleComplete, 'lost: one penalty stroke, two on the hole');
    const c = await next('the next stroke', info, 90);
    check(c?.StrokeNumber === 3 && b && metres(c.BallPosition, r.EndPosition) > 1, `stroke ${c?.StrokeNumber} next, from the ${c?.Player.Surface}`);
  });
}

if (wanted('range')) {
  console.log('The driving range');
  await play('range', ['-range'], {}, 400, async ({ me, next, shot }) => {
    ask(me);
    const i = await next('the range', info, 300);
    if (!i) return;
    console.log(`  ${JSON.stringify(i)}`);
    check([i.RoundId, i.HoleNumber, i.PinPosition, i.BallPosition, i.TargetPosition, i.StrokeNumber].every((v) => v === null) && i.Player.DistanceToTarget > 0, 'no round, hole or place on the earth');
    await sleep(4000);
    const n = shot(100, 16), r = await next('the result', result);
    check(r?.ShotNumber === n && r.HoleStrokes === null && r.EndPosition === null && !r.HoleComplete, `a result without a hole (${r?.EndSurface})`);
  });
}

console.log(failures.length ? `\n${failures.length} check(s) failed` : '\nAll connector checks passed');
process.exit(failures.length ? 1 : 0);
