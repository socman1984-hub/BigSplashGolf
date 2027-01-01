// A player's numbers from their rounds, worked out as the game's own History page does (OTGHistory.cpp's
// Stats and Index, SOTGMainMenuHistory.cpp's HistoryTrends), so both say the same. Distances in metres.
import { LIE, END, SENT } from './round.js';

const YD = 1.09361, FT = 3.28084;

// OTGClubs.cpp: in the bag's order, with a typical full carry in yards
const CLUBS = [
  ['DR', 'Driver', 230], ['MD', 'Mini Driver', 222], ['W2', '2 Wood', 218.5], ['W3', '3 Wood', 215], ['H1', '1 Hybrid', 211], ['W4', '4 Wood', 207],
  ['H2', '2 Hybrid', 204], ['I1', '1 Iron', 202], ['W5', '5 Wood', 200], ['I2', '2 Iron', 198], ['H3', '3 Hybrid', 196], ['W7', '7 Wood', 193],
  ['H4', '4 Hybrid', 190], ['I3', '3 Iron', 188], ['W9', '9 Wood', 184], ['I4', '4 Iron', 180], ['H5', '5 Hybrid', 178], ['WB', '11 Wood', 175],
  ['I5', '5 Iron', 170], ['H6', '6 Hybrid', 168], ['I6', '6 Iron', 160], ['H7', '7 Hybrid', 158], ['I7', '7 Iron', 150], ['H8', '8 Hybrid', 147],
  ['I8', '8 Iron', 140], ['H9', '9 Hybrid', 137], ['I9', '9 Iron', 130], ['PW', 'Pitching Wedge', 118], ['L46', '46° Wedge', 117],
  ['L47', '47° Wedge', 115], ['L48', '48° Wedge', 113], ['AW', 'Approach Wedge', 111], ['L49', '49° Wedge', 110], ['L50', '50° Wedge', 109],
  ['L51', '51° Wedge', 107], ['GW', 'Gap Wedge', 105], ['L52', '52° Wedge', 104], ['L53', '53° Wedge', 101], ['L54', '54° Wedge', 98],
  ['L55', '55° Wedge', 94], ['SW', 'Sand Wedge', 90], ['L56', '56° Wedge', 89], ['L57', '57° Wedge', 85], ['L58', '58° Wedge', 80],
  ['L59', '59° Wedge', 75], ['LW', 'Lob Wedge', 70], ['L60', '60° Wedge', 69], ['L61', '61° Wedge', 65], ['L62', '62° Wedge', 61],
  ['L63', '63° Wedge', 57], ['L64', '64° Wedge', 53], ['PT', 'Putter', 0],
];
const clubAt = code => CLUBS.findIndex(c => c[0] === code);
export const clubName = code => CLUBS[clubAt(code)]?.[1] ?? code;
export const clubOrder = code => { const i = clubAt(code); return i < 0 ? CLUBS.length : i; };
const fullCarry = code => (CLUBS[clubAt(code)]?.[2] ?? 0) / YD;

// Strokes gained: a tour player's average strokes to hole out from there (Mark Broadie's tables, rounded)
const PUTT_FT = [[0, 1], [2, 1.01], [3, 1.04], [4, 1.13], [5, 1.23], [6, 1.34], [7, 1.42], [8, 1.5], [9, 1.56], [10, 1.61], [15, 1.78], [20, 1.87], [30, 1.98], [40, 2.06], [50, 2.14], [60, 2.21], [90, 2.4], [150, 2.7]];
const TEE_YD = [[100, 2.92], [120, 2.99], [140, 2.97], [160, 2.99], [180, 3.05], [200, 3.12], [220, 3.17], [240, 3.25], [260, 3.45], [280, 3.65], [300, 3.71], [320, 3.79], [340, 3.86], [360, 3.92], [380, 3.96], [400, 3.99], [420, 4.02], [440, 4.08], [460, 4.17], [480, 4.28], [500, 4.41], [520, 4.54], [540, 4.65], [560, 4.74], [580, 4.79], [600, 4.82], [700, 5.2]];
const FAIRWAY_YD = [[0, 1.9], [5, 2.1], [10, 2.18], [20, 2.4], [40, 2.6], [60, 2.7], [80, 2.75], [100, 2.8], [120, 2.85], [140, 2.91], [160, 2.98], [180, 3.08], [200, 3.19], [220, 3.32], [240, 3.45], [260, 3.58], [280, 3.69], [300, 3.78], [400, 4.1], [600, 4.8]];
const ROUGH_YD = [[0, 2.05], [5, 2.25], [10, 2.35], [20, 2.59], [40, 2.78], [60, 2.91], [80, 2.96], [100, 3.02], [120, 3.08], [140, 3.15], [160, 3.23], [180, 3.31], [200, 3.42], [220, 3.53], [240, 3.64], [260, 3.74], [280, 3.83], [300, 3.9], [400, 4.2], [600, 4.9]];
const SAND_YD = [[0, 2.2], [5, 2.35], [10, 2.43], [20, 2.53], [40, 2.82], [60, 3.15], [80, 3.24], [100, 3.23], [120, 3.21], [140, 3.22], [160, 3.28], [180, 3.4], [200, 3.55], [220, 3.7], [240, 3.84], [260, 3.93], [280, 4], [300, 4.04], [400, 4.4], [600, 5]];
function lookup(table, x) {
  if (x <= table[0][0]) return table[0][1];
  for (let i = 1; i < table.length; i++) {
    const [a, b] = [table[i - 1], table[i]];
    if (x <= b[0]) return a[1] + (b[1] - a[1]) * (x - a[0]) / (b[0] - a[0]);
  }
  return table.at(-1)[1];
}
export function expected(lie, metres) {
  const yd = metres * YD;
  switch (lie) {
    case LIE.green: return lookup(PUTT_FT, metres * FT);
    case LIE.tee: return lookup(yd >= 100 ? TEE_YD : FAIRWAY_YD, yd);
    case LIE.fairway: case LIE.fringe: case LIE.firstCut: return lookup(FAIRWAY_YD, yd);
    case LIE.sand: return lookup(SAND_YD, yd);
    case LIE.deepRough: return lookup(ROUGH_YD, yd) + 0.15;
    case LIE.native: return lookup(ROUGH_YD, yd) + 0.35;
    case LIE.water: case LIE.oob: return lookup(ROUGH_YD, yd) + 1;
    default: return lookup(ROUGH_YD, yd);
  }
}

export const isPutt = s => s.lie === LIE.green;
const sent = (s, bits) => (s.sent & bits) === bits;
const category = (s, par) => (isPutt(s) ? 'putt' : s.lie === LIE.tee && par >= 4 ? 'tee' : s.fromPin > 27.43 ? 'approach' : 'short');

// Every step of a player's holes that has strokes gained: [hole, shot (null: putts counted for them), category, gained]
export function gains(R, p) {
  const out = [];
  R.holes.forEach((H, h) => {
    const sc = H.scores[p];
    if (!sc || sc.strokes < 0 || sc.picked || sc.shared) return;
    const mine = R.shots.filter(s => s.hole === h && s.player === p);
    mine.forEach((a, k) => {
      const e = expected(a.lie, a.fromPin), b = mine[k + 1];
      let sg;
      if (b) sg = e - expected(b.lie, b.fromPin) - Math.max(1, b.stroke - a.stroke);
      else if (a.end === END.holed) sg = e - 1;
      else {
        const after = expected(a.ended, a.toPin), left = sc.strokes - a.stroke - a.penalty;
        sg = e - after - 1 - a.penalty;
        if (left > 0 && a.ended === LIE.green) out.push([h, null, 'putt', after - left]);
      }
      out.push([h, a, category(a, H.par), sg]);
    });
  });
  return out;
}

export function roundStats(R, p) {
  const st = {
    holes: 0, strokes: 0, par: 0, fairwayChances: 0, fairways: 0, missLeft: 0, missRight: 0, girChances: 0, gir: 0,
    puttHoles: 0, putts: 0, onePutts: 0, threePutts: 0, scrambleChances: 0, scrambles: 0, sandChances: 0, sandSaves: 0,
    penalties: 0, drives: 0, driveSum: 0, longestDrive: 0, approaches: 0, proximitySum: 0, closest: null, longestPutt: 0,
    parCount: [0, 0, 0], parOver: [0, 0, 0], mix: [0, 0, 0, 0, 0],   // (mix: eagles, birdies, pars, bogeys, doubles or worse)
    differential: null, sg: null, sgHoles: 0,
  };
  const hcp = Math.max(0, Math.round(R.players[p].handicap));
  let over = 0;
  R.holes.forEach((H, h) => {
    const sc = H.scores[p];
    if (!sc || sc.strokes < 0) return;
    const d = sc.strokes - H.par, kind = H.par <= 3 ? 0 : H.par === 4 ? 1 : 2;
    st.holes++; st.strokes += sc.strokes; st.par += H.par;
    st.parCount[kind]++; st.parOver[kind] += d;
    st.mix[Math.max(-2, Math.min(2, d)) + 2]++;
    // (each hole at most a net double bogey: par, two, and the handicap's strokes there)
    const given = Math.floor(hcp / 18) + (H.index > 0 && H.index <= hcp % 18 ? 1 : 0);
    over += Math.min(sc.strokes, H.par + 2 + given) - H.par;
    st.penalties += sc.penalties;
    if (sc.shared) return;
    if (sc.fairway >= 0) { st.fairwayChances++; st[['fairways', 'missLeft'][sc.fairway] ?? 'missRight']++; }
    if (sc.gir >= 0) {
      st.girChances++;
      if (sc.gir === 1) st.gir++;
      else { st.scrambleChances++; if (sc.strokes <= H.par && !sc.picked) st.scrambles++; }
    }
    if (sc.putts >= 0) { st.puttHoles++; st.putts += sc.putts; if (sc.putts === 1) st.onePutts++; if (sc.putts >= 3) st.threePutts++; }
    let sand = false;
    for (const s of R.shots) {
      if (s.hole !== h || s.player !== p) continue;
      if (s.lie === LIE.tee && H.par >= 4 && s.stroke === 1 && s.end !== END.water && s.end !== END.oob && s.total > 50) {
        st.drives++; st.driveSum += s.total; st.longestDrive = Math.max(st.longestDrive, s.total);
      }
      if (!isPutt(s) && s.fromPin > 27.43 && (s.end === END.holed || (s.end === END.rest && s.ended === LIE.green))) {
        st.approaches++; st.proximitySum += s.toPin; st.closest = Math.min(st.closest ?? Infinity, s.toPin);
      }
      if (isPutt(s) && s.end === END.holed) st.longestPutt = Math.max(st.longestPutt, s.fromPin);
      // (a sand save: from a bunker within 50 yards, down in two from there)
      if (!sand && s.lie === LIE.sand && s.fromPin < 45.7) { sand = true; st.sandChances++; if (!sc.picked && sc.strokes - s.stroke + 1 <= 2) st.sandSaves++; }
    }
  });
  if (st.holes >= 9) st.differential = over * 18 / st.holes;
  const steps = gains(R, p);
  if (steps.length) {
    st.sg = { tee: 0, approach: 0, short: 0, putt: 0 };
    for (const [, , cat, v] of steps) st.sg[cat] += v;
    st.sgHoles = new Set(steps.map(s => s[0])).size;
  }
  return st;
}

// A handicap-like index from the newest 20 differentials, against par and not a course rating; null: fewer than three
export function indexOf(newestFirst) {
  const d = newestFirst.slice(0, 20).sort((a, b) => a - b), n = d.length;
  if (n < 3) return null;
  const use = n <= 5 ? 1 : n <= 8 ? 2 : n <= 11 ? 3 : n <= 14 ? 4 : n <= 16 ? 5 : n <= 18 ? 6 : n === 19 ? 7 : 8;
  const adjust = n === 3 ? -2 : n === 4 || n === 6 ? -1 : 0;
  return Math.max(-10, d.slice(0, use).reduce((a, b) => a + b, 0) / use + adjust);
}

// A player's rounds, oldest first, each with its numbers and the index after it (from all their rounds)
export function rowsOf(rounds, who) {
  const rows = [], newest = [];
  for (const R of [...rounds].sort((a, b) => a.start - b.start)) {
    const p = R.players.findIndex(x => x.who === who);
    if (p < 0) continue;
    const st = roundStats(R, p);
    if (!st.holes) continue;
    if (st.differential !== null) newest.unshift(st.differential);
    rows.push({ R, p, st, index: indexOf(newest) });
  }
  return rows;
}

export const toPar18 = st => (st.strokes - st.par) * 18 / st.holes;
const mean = a => a.reduce((s, x) => s + x, 0) / a.length;
const spread = a => { const m = mean(a); return a.length > 1 ? Math.sqrt(a.reduce((s, x) => s + (x - m) ** 2, 0) / (a.length - 1)) : 0; };

const PUTT_BANDS = [[3, '0–3 ft'], [6, '3–6 ft'], [10, '6–10 ft'], [20, '10–20 ft'], [40, '20–40 ft'], [Infinity, '40 ft +']];
export const MONITOR = ['ballSpeed', 'launch', 'direction', 'totalSpin', 'spinAxis', 'clubSpeed', 'smash', 'attack', 'path', 'face', 'loft'];

// The rounds added up
export function totals(rows) {
  const keys = ['holes', 'fairways', 'fairwayChances', 'missLeft', 'missRight', 'gir', 'girChances', 'putts', 'puttHoles', 'threePutts', 'scrambles', 'scrambleChances', 'sandSaves', 'sandChances', 'penalties'];
  const T = Object.fromEntries(keys.map(k => [k, rows.reduce((n, r) => n + r.st[k], 0)]));
  T.rounds = rows.length;
  T.mix = [0, 1, 2, 3, 4].map(i => rows.reduce((n, r) => n + r.st.mix[i], 0));
  T.par = [0, 1, 2].map(i => ({ holes: rows.reduce((n, r) => n + r.st.parCount[i], 0), over: rows.reduce((n, r) => n + r.st.parOver[i], 0) }));
  T.average = rows.length ? mean(rows.map(r => toPar18(r.st))) : null;
  const full = rows.filter(r => r.st.holes === 18);
  T.best = full.length ? full.reduce((a, b) => (b.st.strokes < a.st.strokes ? b : a)) : null;
  T.longestDrive = Math.max(0, ...rows.map(r => r.st.longestDrive));
  T.longestPutt = Math.max(0, ...rows.map(r => r.st.longestPutt));
  const withSg = rows.filter(r => r.st.sg);
  T.sg = withSg.length ? Object.fromEntries(['tee', 'approach', 'short', 'putt'].map(k => [k, mean(withSg.map(r => r.st.sg[k] * 18 / r.st.sgHoles))])) : null;
  // each putt by how far it was: holed, and the holes that took three from there
  T.putting = PUTT_BANDS.map(([, name]) => ({ name, putts: 0, made: 0, three: 0 }));
  const band = s => T.putting[PUTT_BANDS.findIndex(b => s.fromPin * FT < b[0])];
  for (const { R, p } of rows) {
    R.holes.forEach((H, h) => {
      const sc = H.scores[p];
      if (sc?.shared) return;
      const putts = R.shots.filter(s => s.hole === h && s.player === p && isPutt(s));
      for (const s of putts) { const b = band(s); b.putts++; if (s.end === END.holed) b.made++; }
      if (putts.length >= 3 && sc?.strokes >= 0) band(putts[0]).three++;
    });
  }
  return T;
}

// Each club's full swings (not chips, and the driver off the tee only), in the bag's order
export function clubsOf(rows) {
  const by = new Map();
  for (const { R, p } of rows) for (const s of R.shots) {
    if (s.player !== p || R.holes[s.hole]?.scores[p]?.shared || isPutt(s) || s.club === 'PT') continue;
    const full = fullCarry(s.club);
    if (full <= 0 || s.carry < full * 0.6 || (s.club === 'DR' && s.lie !== LIE.tee)) continue;
    if (!by.has(s.club)) by.set(s.club, []);
    by.get(s.club).push(s);
  }
  return [...by].filter(([, l]) => l.length >= 2).sort((a, b) => clubOrder(a[0]) - clubOrder(b[0])).map(([code, l]) => {
    const off = l.map(s => s.offline), carry = l.map(s => s.carry), of = l.length;
    return {
      code, name: clubName(code), shots: of, carry: mean(carry), spread: spread(carry), total: mean(l.map(s => s.total)), longest: Math.max(...l.map(s => s.total)),
      offline: mean(off), offlineSpread: spread(off), left: off.filter(o => o < -3).length / of, right: off.filter(o => o > 3).length / of,
      monitor: Object.fromEntries(MONITOR.map(k => { const v = l.filter(s => sent(s, SENT[k])).map(s => s[k]); return [k, v.length ? mean(v) : null]; })),
    };
  });
}
export const shotSent = (s, k) => sent(s, SENT[k]);

// What stands out, said in words. fmt: { par(over), pct(a, b), side(metres), away: '5 m' as the player's units have it }
export function notes(rows, T, fmt) {
  const out = [], n = rows.length;
  if (n >= 6) {
    const s = rows.map(r => toPar18(r.st)), was = mean(s.slice(0, n - 5 >= 5 ? n - 5 : n >> 1)), now = mean(s.slice(n - Math.min(5, n >> 1)));
    if (Math.abs(was - now) >= 0.8) out.push(now < was
      ? `Getting better: your latest rounds average ${(was - now).toFixed(1)} shots fewer than before (${fmt.par(now)} against ${fmt.par(was)} a round).`
      : `Your latest rounds average ${(now - was).toFixed(1)} shots more than before (${fmt.par(now)} against ${fmt.par(was)} a round).`);
  }
  if (T.sg) {
    const parts = [['off the tee', T.sg.tee, 'your driving'], ['on approach shots', T.sg.approach, 'your irons'], ['around the green', T.sg.short, 'chipping and pitching'], ['putting', T.sg.putt, 'your putting']].sort((a, b) => a[1] - b[1]);
    const [w, b] = [parts[0], parts[3]];
    if (w[1] < 0) out.push(`Against a tour player, you lose the most ${w[0]} (${Math.abs(w[1]).toFixed(1)} strokes a round) and do best ${b[0]}. Practice ${w[2]} first.`);
  }
  const drives = rows.flatMap(({ R, p }) => R.shots.filter(s => s.player === p && s.club === 'DR' && s.lie === LIE.tee && s.carry >= fullCarry('DR') * 0.6 && !R.holes[s.hole]?.scores[p]?.shared)).map(s => s.offline);
  if (drives.length >= 5) {
    const l = drives.filter(o => o < -5).length, r = drives.filter(o => o > 5).length, side = r > l ? 'right' : 'left', miss = Math.max(l, r);
    if (miss * 100 >= drives.length * 45) out.push(`With the driver you miss to the ${side}: ${miss} of ${drives.length} drives finished more than ${fmt.away} ${side}, ${fmt.side(mean(drives))} on average.`);
  }
  if (T.puttHoles >= 18 && T.threePutts) {
    const far = T.putting.slice(4).reduce((a, b) => ({ putts: a.putts + b.putts, three: a.three + b.three }));
    out.push(`You average ${(T.threePutts * 18 / T.puttHoles).toFixed(1)} three-putts a round${far.three ? `, ${far.three} of them in all from 20 ft or further` : ''}.`);
  }
  const pars = T.par.map((x, i) => ({ par: i + 3, holes: x.holes, avg: x.over / x.holes })).filter(x => x.holes >= 3).sort((a, b) => a.avg - b.avg);
  if (pars.length > 1 && pars[0].avg !== pars.at(-1).avg) out.push(`Par ${pars[0].par}s are your best holes (${fmt.par(pars[0].avg)} a hole) and par ${pars.at(-1).par}s your hardest (${fmt.par(pars.at(-1).avg)}).`);
  if (T.girChances >= 18 && T.scrambleChances >= 9) out.push(`You hit ${fmt.pct(T.gir, T.girChances)} of greens, and when you miss one you still make par ${fmt.pct(T.scrambles, T.scrambleChances)} of the time.`);
  return out;
}
