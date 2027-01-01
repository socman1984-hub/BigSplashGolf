// Which green is which hole's, on a course marked from its aerial photo (lib/mapping.js): the greens, tee
// boxes and fairways found there are put in the order that fits the scorecard best. For every hole, the
// ways it could be played - a tee box, along a fairway (two for a par 5) or straight, to a green - are
// scored by how near their length is to the card's; then the holes are chained one after another, each
// green and fairway used once, with the walk from each green to the next tee short and the round starting
// and ending at the clubhouse. The best few thousand chains are kept at each hole (a beam search).
//
// Places are [x, y] in metres, any way round; lengths are yards, as a card gives them.

const YD = 1.0936;
const dist = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1]);
const len = (p) => p.slice(1).reduce((s, q, i) => s + dist(p[i], q), 0);
export const yards = (line) => len(line) * YD;
const USUAL = { 3: 165, 4: 380, 5: 510, 6: 620 };   // (a hole the card gives no length for)
const BEAM = 2500, WAYS = 140;

export const middle = (pts) => {
  let a = 0, x = 0, y = 0;
  pts.forEach((p, i) => { const q = pts[(i + 1) % pts.length], f = p[0] * q[1] - q[0] * p[1]; a += f; x += (p[0] + q[0]) * f; y += (p[1] + q[1]) * f; });
  return Math.abs(a) < 1e-9 ? pts[0] : [x / (3 * a), y / (3 * a)];
};

// The line down the middle of a long outline: its two ends, and between them halfway from side to side
export function midline(pts, n = 9) {
  const P = [...pts, pts[0]], at = [0];
  for (let i = 1; i < P.length; i++) at.push(at[i - 1] + dist(P[i - 1], P[i]));
  const L = at[at.length - 1];
  const on = (s) => { s = ((s % L) + L) % L; let i = 1; while (at[i] < s) i++; const f = (s - at[i - 1]) / (at[i] - at[i - 1] || 1); return [P[i - 1][0] + (P[i][0] - P[i - 1][0]) * f, P[i - 1][1] + (P[i][1] - P[i - 1][1]) * f]; };
  const N = 120, ring = Array.from({ length: N }, (_, i) => on((i * L) / N));
  // (the ends: the two places furthest from each other going round by the middle - for a bent fairway
  // the furthest apart in a straight line are still its ends)
  let a = 0, b = 0, far = -1;
  for (let i = 0; i < N; i++) for (let j = i + 1; j < N; j++) { const d = dist(ring[i], ring[j]); if (d > far) { far = d; a = i; b = j; } }
  const one = b - a, two = N - one, out = [];
  for (let k = 0; k <= n; k++) {
    const u = on(((a + (one * k) / n) * L) / N), v = on(((a - (two * k) / n) * L) / N);
    out.push([(u[0] + v[0]) / 2, (u[1] + v[1]) / 2]);
  }
  return out;
}

// The sharpest bends of a line alone (at most two), with its ends
export function bends(line, slack = 9, most = 2) {
  const off = (p, a, b) => { const l = dist(a, b) || 1; return Math.abs((p[0] - a[0]) * (b[1] - a[1]) - (p[1] - a[1]) * (b[0] - a[0])) / l; };
  const keep = new Set([0, line.length - 1]);
  for (let k = 0; k < most; k++) {
    const ix = [...keep].sort((p, q) => p - q);
    let best = slack, at = -1;
    for (let s = 1; s < ix.length; s++) for (let i = ix[s - 1] + 1; i < ix[s]; i++) { const d = off(line[i], line[ix[s - 1]], line[ix[s]]); if (d > best) { best = d; at = i; } }
    if (at < 0) break;
    keep.add(at);
  }
  return [...keep].sort((p, q) => p - q).map((i) => line[i]);
}

const turned = (p) => {
  let m = 0;
  for (let i = 2; i < p.length; i++) {
    const t = Math.abs(Math.atan2(p[i][1] - p[i - 1][1], p[i][0] - p[i - 1][0]) - Math.atan2(p[i - 1][1] - p[i - 2][1], p[i - 1][0] - p[i - 2][0]));
    m = Math.max(m, Math.min(t, 2 * Math.PI - t));
  }
  return (m * 180) / Math.PI;
};
// Where a tee box is played from, going to a place: its end away from it, a few metres in
export function teeSpot(pts, to) {
  const c = middle(pts), d = dist(c, to) || 1, ux = (c[0] - to[0]) / d, uy = (c[1] - to[1]) / d;
  const back = Math.max(...pts.map((p) => (p[0] - c[0]) * ux + (p[1] - c[1]) * uy)) - 4;
  return back > 3 ? [c[0] + ux * back, c[1] + uy * back] : c;
}

// The line a hole is played along: [tee, bends .., green]
export function holeLine(tee, fairways, green) {
  const g = middle(green);
  let mid = [];
  for (const f of fairways) {
    let m = midline(f);
    const from = mid.length ? mid[mid.length - 1] : middle(tee);
    if (dist(from, m[0]) > dist(from, m[m.length - 1])) m = m.reverse();
    mid = [...mid, ...m];
  }
  const t = teeSpot(tee, mid[0] || g);
  return bends([t, ...mid.slice(1, -1), g]);
}

// greens, tees, fairways: [{ id, pts }]. card: [{ par, yards: [the longest first] }] by hole. club: where the
// clubhouse is. fixed: { hole number: { green, tee, fairways } } already settled (ids; any of them left out).
// -> { holes: [{ number, green, tee, fairways, line, yards, walk, other }], spare } - other: another green
// this hole's might as well be - or { error }
export function orderHoles({ greens, tees, fairways, card, club = null, fixed = {} }) {
  const G = new Map(greens.map((g) => [g.id, { ...g, c: middle(g.pts) }])), T = new Map(tees.map((t) => [t.id, { ...t, c: middle(t.pts) }]));
  const F = new Map(fairways.map((f) => [f.id, { ...f, mid: midline(f.pts) }]));
  const need = card.length;
  if (G.size < need) return { error: `The card has ${need} holes and only ${G.size} greens are marked` };
  if (!T.size) return { error: 'No tees are marked' };
  // the ways along fairway: one, either way round, or two end to end
  const ends = [...F.values()].flatMap((f) => [{ ids: [f.id], p: f.mid }, { ids: [f.id], p: [...f.mid].reverse() }]);
  const chains = [...ends];
  for (const a of ends) for (const b of ends) {
    if (a.ids[0] === b.ids[0] || dist(a.p[a.p.length - 1], b.p[0]) > 110) continue;
    if (dist(a.p[0], b.p[b.p.length - 1]) > dist(a.p[0], a.p[a.p.length - 1])) chains.push({ ids: [a.ids[0], b.ids[0]], p: [...a.p, ...b.p] });
  }
  const ways = card.map(() => []);
  for (const g of G.values()) {
    for (const ch of [{ ids: [], p: [] }, ...chains.filter((c) => dist(c.p[c.p.length - 1], g.c) < 90)]) {
      const to = ch.p[0] || g.c, L = [];
      for (const t of T.values()) {
        const spot = teeSpot(t.pts, to), straight = dist(spot, g.c);
        if (straight < 50) continue;
        if (ch.ids.length && (dist(spot, ch.p[0]) > 250 || turned([spot, ch.p[0], ch.p[ch.p.length - 1], g.c]) > 80)) continue;
        L.push({ t, spot, yd: ch.ids.length ? yards(bends([spot, ...ch.p.slice(1, -1), g.c])) : straight * YD });
      }
      card.forEach((h, i) => {
        const fix = fixed[i + 1] || {};
        if (fix.green && fix.green !== g.id) return;
        if (fix.fairways && (fix.fairways.length !== ch.ids.length || !fix.fairways.every((id) => ch.ids.includes(id)))) return;
        if (!fix.fairways && (h.par === 3 ? ch.ids.length : ch.ids.length === 2 && h.par && h.par < 5)) return;
        const settled = fix.green && fix.tee;
        const yd = (h.yards || []).filter((y) => y > 0), want = yd[0] || USUAL[h.par] || 380, soft = yd.length ? 6 : 25;
        const bare = h.par !== 3 && !ch.ids.length ? 8 : ch.ids.length === 1 && h.par === 5 ? 4 : 0;
        for (const q of L) {
          if (fix.tee && fix.tee !== q.t.id) continue;
          // (the card's back tee, or the next when that one can't be seen)
          const off = Math.min(Math.abs(q.yd - want), yd[1] ? Math.abs(q.yd - yd[1]) + 6 : Infinity);
          if (off > (yd.length ? 150 : 200) && !settled) continue;
          // (and its other tees about where they'd be: in front of this one)
          // (a back tee hidden under trees is a long way off: no worse than a hole with no fairway and a bad fit.
          // A fairway made use of counts for it: one left over is somebody's)
          let cost = Math.min(off, 60) / soft + Math.max(0, off - 60) / 20 + bare - 5 * ch.ids.length;
          for (const y of yd.slice(1)) cost += Math.min(24, ...L.filter((o) => dist(o.t.c, q.t.c) * YD < (want - y) * 1.5 + 30).map((o) => Math.abs(o.yd - y))) / 12;
          ways[i].push({ cost, g, t: q.t, spot: q.spot, ids: ch.ids, yd: q.yd });
        }
      });
    }
  }
  const none = ways.findIndex((w) => !w.length);
  if (none >= 0) return { error: `Nothing marked fits hole ${none + 1} (par ${card[none].par || '?'}${card[none].yards?.[0] ? `, ${card[none].yards[0]} yards` : ''}): a green, a tee or a fairway may be missing, or the card may be another course's` };
  let beam = [{ cost: 0, at: club, greens: '', used: new Set(), path: [] }];
  for (let i = 0; i < need; i++) {
    const next = [];
    for (const b of beam) for (const w of ways[i].sort((p, q) => p.cost - q.cost).slice(0, WAYS)) {
      if (b.used.has(w.g.id) || w.ids.some((id) => b.used.has(id))) continue;
      let walk = b.at ? dist(b.at, w.spot) : 0;
      // (the turn: back at the clubhouse, as like as not)
      if (i === 9 && club) walk = Math.min(walk, dist(club, w.spot) + 110);
      let cost = b.cost + w.cost + Math.min(walk / 32, (walk + 270) / 100);
      // (two holes can share a tee box, but seldom do)
      if (b.path.some((q) => q.t.id === w.t.id)) cost += 3;
      if (i === need - 1 && club) cost += dist(w.g.c, club) / 23;
      next.push({ cost, b, w, walk });
    }
    next.sort((p, q) => p.cost - q.cost);
    beam = [];
    const seen = new Set();
    for (const { cost, b, w, walk } of next) {
      const used = new Set([...b.used, w.g.id, ...w.ids]), key = `${w.g.id}|${[...used].sort().join()}`;
      if (seen.has(key)) continue;
      seen.add(key);
      beam.push({ cost, at: w.g.c, used, path: [...b.path, { ...w, walk }] });
      if (beam.length >= BEAM) break;
    }
    if (!beam.length) return { error: `No order fits the card past hole ${i}: a green or a fairway may be missing, or marked twice` };
  }
  const best = beam[0];
  // (nearly as good an order with another green for a hole: that hole is doubtful)
  const close = beam.filter((b) => b.cost < best.cost + 4);
  const holes = best.path.map((w, i) => {
    const other = close.map((b) => b.path[i].g.id).find((id) => id !== w.g.id);
    const line = holeLine(w.t.pts, w.ids.map((id) => F.get(id).pts), w.g.pts);
    return { number: i + 1, green: w.g.id, tee: w.t.id, fairways: w.ids, line, yards: Math.round(yards(line)), walk: Math.round(w.walk), ...(other ? { other } : {}) };
  });
  return { holes, spare: greens.filter((g) => !best.used.has(g.id)).map((g) => g.id) };
}

// The rest of the tees, each to the hole it's in front of the back tee of: { tee id: hole number }
export function shareTees(holes, tees, card = []) {
  const out = {}, main = new Map();
  // (one two holes use: the one whose length fits the card better with it)
  const off = (h) => Math.abs(h.yards - (card[h.number - 1]?.yards?.[0] || h.yards));
  for (const h of [...holes].sort((a, b) => off(b) - off(a))) main.set(h.tee, h.number);
  for (const t of tees) {
    if (main.has(t.id)) { out[t.id] = main.get(t.id); continue; }
    const c = middle(t.pts);
    let best = 1e9;
    for (const h of holes) {
      const total = len(h.line);
      let s = 0;
      for (let i = 1; i < h.line.length; i++) {
        const a = h.line[i - 1], b = h.line[i], l = dist(a, b) || 1;
        const k = Math.max(i === 1 ? -25 / l : 0, Math.min(1, ((c[0] - a[0]) * (b[0] - a[0]) + (c[1] - a[1]) * (b[1] - a[1])) / (l * l)));
        const along = s + k * l, across = dist(c, [a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k]);
        s += l;
        if (along > Math.min(200, total * 0.5) || across > 25 + Math.max(0, along) * 0.3) continue;
        // (what's left of the hole from it, beside the card's other tees)
        const left = (total - along) * YD, other = (card[h.number - 1]?.yards || []).slice(1).filter((y) => y > 0);
        const cost = across * 2 + Math.abs(along) * 0.3 + (other.length ? Math.min(60, ...other.map((y) => Math.abs(y - left))) : 0);
        if (cost < best) { best = cost; out[t.id] = h.number; }
      }
    }
  }
  return out;
}
