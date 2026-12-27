// A hole from above with the shots played on it, the tee at the bottom, and any of them played again. The
// hole's shapes come from the course's design in the backup; without one, there's the tee, the green and the shots.
import { unzip, text } from './open.js';
import { END, LIE } from './round.js';
import { isPutt } from './numbers.js';
import { h, svg, dropdown, units } from './draw.js';

const FLAG = 14;   // (room above for the flag, in pixels)
const COURSE_MOST = 32 * 1024 * 1024;
const LAYERS = ['rough', 'native', 'woods', 'fairway', 'tee', 'green', 'bunker', 'water'];

const point = p => {
  const [x, z] = Array.isArray(p) ? p : [p?.x, p?.z];
  return Number.isFinite(x) && Number.isFinite(z) ? [x, z] : null;
};

// A course from the backup: its folder's id, its name and its outlines
export async function readCourse(b) {
  const j = JSON.parse(text(await unzip(b.subarray(4), COURSE_MOST)));
  const features = j.real?.features ?? {}, shapes = [];
  for (const kind of LAYERS) for (const f of Array.isArray(features[kind]) ? features[kind] : []) {
    const pts = (Array.isArray(f?.pts) ? f.pts : []).map(point).filter(Boolean);
    if (pts.length < 3) continue;
    const xs = pts.map(p => p[0]), zs = pts.map(p => p[1]);
    shapes.push({ kind, island: !!f.hole, pts, box: [xs.reduce((a, c) => Math.min(a, c)), zs.reduce((a, c) => Math.min(a, c)), xs.reduce((a, c) => Math.max(a, c)), zs.reduce((a, c) => Math.max(a, c))] });
  }
  const trees = [...(j.real?.trees ?? []), ...(j.real?.userTrees ?? [])].map(point).filter(Boolean);
  return { id: String(j.id ?? ''), name: String(j.name ?? ''), shapes, trees };
}

// (a course moved or made again since: its greens aren't where this round's flags were)
const fits = (course, hole) => course.shapes.some(s => s.kind === 'green' && hole.pin[0] > s.box[0] - 30 && hole.pin[0] < s.box[2] + 30 && hole.pin[2] > s.box[1] - 30 && hole.pin[2] < s.box[3] + 30);

export const resultWords = s => (s.end === END.holed ? 'Holed' : s.end === END.water ? 'Water' : s.end === END.oob ? 'Out of bounds'
  : ({ [LIE.green]: 'Green', [LIE.fringe]: 'Fringe', [LIE.fairway]: 'Fairway', [LIE.tee]: 'Tee', [LIE.firstCut]: 'First cut', [LIE.rough]: 'Rough', [LIE.deepRough]: 'Deep rough', [LIE.native]: 'Tall grass', [LIE.path]: 'Path', [LIE.sand]: 'Bunker', [LIE.water]: 'Water', [LIE.oob]: 'Out of bounds' }[s.ended] ?? '–'));

// its flight, or straight from where it started to where it stopped
const flight = s => (s.points.length > 1 ? s : { points: [s.start, s.rest], times: [0, 1.5] });
function ballAt(f, t) {
  const { points: P, times: T } = f;
  let i = 1;
  while (i < T.length - 1 && T[i] < t) i++;
  const u = Math.max(0, Math.min(1, (t - T[i - 1]) / Math.max(1e-4, T[i] - T[i - 1])));
  return { i, at: P[i - 1].map((v, k) => v + (P[i][k] - v) * u) };
}

// The map and its controls for one hole. shots: one player's, in order; course: a promise of its shapes, or null
export function holeView(hole, shots, course, picked) {
  const box = h('div', { class: 'map' }), side = h('div', { class: 'side' });
  const tee = [hole.tee[0], hole.tee[2]], pin = [hole.pin[0], hole.pin[2]];
  const far = Math.hypot(pin[0] - tee[0], pin[1] - tee[1]) || 1, up = far > 1 ? [(pin[0] - tee[0]) / far, (pin[1] - tee[1]) / far] : [0, 1], right = [up[1], -up[0]];
  const frame = (x, z) => { const a = x - tee[0], b = z - tee[1]; return [a * right[0] + b * right[1], a * up[0] + b * up[1]]; };
  const place = p => frame(p[0], p[2]);

  let shapes = null, on = shots.length ? 0 : -1, playing = 0, speed = 2, W = 0, drawn = null;

  // what's in view: the hole and every shot, or just around a putt
  const around = pts => {
    const xs = pts.map(p => p[0]), ys = pts.map(p => p[1]);
    return [Math.min(...xs), Math.min(...ys), Math.max(...xs), Math.max(...ys)];
  };
  const whole = around([[0, 0], place(hole.pin), ...shots.flatMap(s => flight(s).points.map(place))]);
  const close = s => { const b = around([place(hole.pin), ...flight(s).points.map(place)]), m = Math.max(6, (b[3] - b[1]) * 0.35); return [b[0] - m, b[1] - m, b[2] + m, b[3] + m]; };

  function draw(view, moving) {
    const H = Math.round(Math.min(620, Math.max(400, W * 1.15, window.innerHeight * 0.62)));
    const pad = view === whole ? 22 : 0, vw = view[2] - view[0], vh = view[3] - view[1];
    const k = Math.min((W - pad * 2) / Math.max(40, vw), (H - pad * 2 - FLAG) / Math.max(20, vh)), cx = (view[0] + view[2]) / 2, cy = (view[1] + view[3]) / 2;
    const px = ([x, y]) => [W / 2 + (x - cx) * k, (H + FLAG) / 2 - (y - cy) * k], P = p => px(place(p));
    const path = pts => pts.map((q, i) => `${i ? 'L' : 'M'}${q[0].toFixed(1)} ${q[1].toFixed(1)}`).join('');
    const g = svg('svg', { width: W, height: H, viewBox: `0 0 ${W} ${H}`, role: 'img', 'aria-label': `Hole ${hole.number} from above, with ${shots.length} shots. The list has each one's numbers.` });
    g.append(svg('rect', { width: W, height: H, class: 'ground' }));
    if (shapes) {
      // (only what's in view: a circle round it, as the course lies north up)
      const reach = Math.hypot(W, H) / 2 / k, mid = [tee[0] + cx * right[0] + cy * up[0], tee[1] + cx * right[1] + cy * up[1]];
      const near = b => b[0] < mid[0] + reach && b[2] > mid[0] - reach && b[1] < mid[1] + reach && b[3] > mid[1] - reach;
      for (const kind of LAYERS) {
        const d = shapes.shapes.filter(s => s.kind === kind && near(s.box)).map(s => `${path(s.pts.map(p => px(frame(...p))))}Z`).join('');
        if (d) g.append(svg('path', { d, class: `on-${kind}`, 'fill-rule': 'evenodd' }));
      }
      const r = Math.max(2, 3.5 * k), dots = shapes.trees.filter(p => near([...p, ...p])).slice(0, 1500).map(p => px(frame(...p)));
      if (dots.length) g.append(svg('path', { d: dots.map(q => `M${q[0].toFixed(1)} ${q[1].toFixed(1)}h0`).join(''), class: 'trees', 'stroke-width': 2 * r }));
    } else {
      const c = P(hole.pin), t = P(hole.tee);
      g.append(svg('circle', { cx: c[0], cy: c[1], r: 13 * k, class: 'on-green' }), svg('rect', { x: t[0] - 4 * k, y: t[1] - 3 * k, width: 8 * k, height: 6 * k, class: 'on-tee' }));
    }
    if (view === whole) {
      const step = units.metric ? 50 : 45.72;
      for (let d = step; d < hole.length + 30; d += step) {
        const y = px([0, d])[1];
        if (y > 14 && y < H - 4) g.append(svg('line', { x1: 0, x2: W, y1: y, y2: y, class: 'yards' }), svg('text', { x: 6, y: y - 4, class: 'yards-text' }, Math.round(units.value(d))));
      }
    }
    const f = P(hole.pin);
    g.append(svg('circle', { cx: f[0], cy: f[1], r: Math.max(2, 0.054 * k), class: 'cup' }), svg('path', { d: `M${f[0]} ${f[1]}v-22`, class: 'pole' }), svg('path', { d: `M${f[0]} ${f[1] - 22}l12 4l-12 5z`, class: 'flag' }));
    // each shot's line over a darker one, through the air and then along the ground
    shots.forEach((s, i) => {
      if (moving && i > on) return;
      const F = flight(s), live = moving && i === on, q = F.points.map(P), n = live ? 0 : q.length, e = P(s.rest);
      const air = s.carryT >= 0 ? F.times.filter(t => t <= s.carryT + 1e-3).length : 0;
      const cls = i === on ? ' picked' : '';
      if (n) {
        g.append(svg('path', { d: path(q), class: 'under' }));
        if (air > 1) g.append(svg('path', { d: path(q.slice(0, air)), class: `air${cls}` }));
        g.append(svg('path', { d: path(q.slice(Math.max(0, air - 1))), class: `roll${cls}` }));
      }
      if (live) return;
      if (s.end === END.water || s.end === END.oob) g.append(svg('path', { d: `M${e[0] - 5} ${e[1] - 5}l10 10m0 -10l-10 10`, class: 'lost' }));
      else g.append(svg('circle', { cx: e[0], cy: e[1], r: i === on ? 6 : 4, class: `end${cls}` }));
      if (!isPutt(s) || view !== whole) g.append(svg('text', { x: e[0] + 9, y: e[1] + 4, class: `num${cls}` }, s.stroke));
    });
    drawn = { g, P, k, path };
    box.replaceChildren(g);
  }

  // the shot from the side: how high, over how far
  function drawSide(moving) {
    const s = shots[on];
    side.replaceChildren();
    if (!s || isPutt(s) || s.points.length < 3 || s.apex < 1) return null;
    const H = 96, y0 = s.points[0][1], along = p => Math.hypot(p[0] - s.points[0][0], p[2] - s.points[0][2]);
    const q = s.points.map(p => [along(p), p[1] - y0]), most = Math.max(1, ...q.map(p => p[0])), top = Math.max(s.apex, ...q.map(p => p[1])), low = Math.min(0, ...q.map(p => p[1]));
    const X = v => 8 + (W - 16) * v / most, Y = v => H - 10 - (H - 30) * (v - low) / Math.max(1, top - low), P = p => [X(along(p)), Y(p[1] - y0)];
    const d = q.map((p, i) => `${i ? 'L' : 'M'}${X(p[0]).toFixed(1)} ${Y(p[1]).toFixed(1)}`).join('');
    const g = svg('svg', { width: W, height: H, viewBox: `0 0 ${W} ${H}`, role: 'img', 'aria-label': `From the side: ${units.height(s.apex)} high, ${units.distance(s.carry)} carry` });
    g.append(svg('line', { x1: 8, x2: W - 8, y1: Y(0), y2: Y(0), class: 'floor' }), svg('path', { d, class: moving ? 'arc faint' : 'arc' }), svg('text', { x: 8, y: 13 }, `From the side · ${units.height(s.apex)} high`));
    side.append(g);
    return { g, P };
  }

  const viewOf = s => (s && isPutt(s) && s.fromPin < 40 ? close(s) : whole);
  function still() { if (!W) return; draw(whole, false); drawSide(false); }
  function choose(i, tell = true) { on = i; if (tell) picked(i); }

  function stop() { playing++; button.textContent = 'Play the hole'; one.disabled = !shots.length; }
  // plays shots from i to j, one after another
  async function play(i, j) {
    const run = ++playing;
    button.textContent = 'Stop';
    one.disabled = true;
    box.scrollIntoView({ block: 'nearest' });
    for (; i <= j; i++) {
      choose(i);
      const s = shots[i], F = flight(s), last = F.times.at(-1);
      draw(viewOf(s), true);
      const flat = drawSide(true);
      const trail = svg('path', { class: 'air picked' }), under = svg('path', { class: 'under' }), shadow = svg('circle', { r: 3, class: 'shadow' }), ball = svg('circle', { r: 5, class: 'ball' }), dot = svg('circle', { r: 4, class: 'ball' });
      drawn.g.append(under, trail, shadow, ball);
      flat?.g.append(dot);
      const { P, path } = drawn, y0 = F.points[0][1];
      const done = await new Promise(end => {
        let t0 = null, t = 0;
        const step = now => {
          if (run !== playing || !box.isConnected) return end(false);
          t += t0 === null ? 0 : Math.min(0.1, (now - t0) / 1000) * speed;
          t0 = now;
          const { i: n, at } = ballAt(F, t), c = P(at), high = Math.max(0, at[1] - y0), d = path([...F.points.slice(0, n).map(P), c]);
          under.setAttribute('d', d); trail.setAttribute('d', d);
          shadow.setAttribute('cx', c[0]); shadow.setAttribute('cy', c[1]);
          ball.setAttribute('cx', c[0]); ball.setAttribute('cy', c[1] - Math.min(26, high * 0.6)); ball.setAttribute('r', 5 + Math.min(4, high / 10));
          if (flat) { const q = flat.P(at); dot.setAttribute('cx', q[0]); dot.setAttribute('cy', q[1]); }
          if (t < last) requestAnimationFrame(step); else setTimeout(() => end(run === playing), 600);
        };
        requestAnimationFrame(step);
      });
      if (!done) { if (run === playing) stop(); return; }
    }
    stop();
    still();
  }

  const button = h('button', { type: 'button', class: 'go', disabled: !shots.length, on: { click: () => { if (button.textContent === 'Stop') { stop(); still(); } else play(0, shots.length - 1); } } }, 'Play the hole');
  const one = h('button', { type: 'button', class: 'go plain', disabled: !shots.length, on: { click: () => play(on, on) } }, 'Play this shot');
  const pace = dropdown('Speed', [['1', 'Real time'], ['2', 'Twice as fast'], ['4', 'Four times']], '2', v => { speed = +v; });
  const from = h('p', { class: 'small' });
  let was = 0;
  new ResizeObserver(([e]) => { const w = Math.round(e.contentRect.width); if (w && w !== was) { was = W = w; stop(); still(); } }).observe(box);
  Promise.resolve(course).then(c => {
    if (c && fits(c, hole)) { shapes = c; from.textContent = 'Course map © OpenStreetMap contributors'; }
    else from.textContent = c ? 'The course in your backup has moved since this round, so its shapes aren’t drawn.' : 'This course’s design isn’t in your backup, so only your shots are drawn.';
    if (button.textContent !== 'Stop') still();
  });
  return {
    el: h('div', { class: 'hole-map' }, box, side, h('div', { class: 'play' }, button, one, pace), from),
    pick(i) { stop(); choose(i, false); still(); },
    stop,
  };
}
