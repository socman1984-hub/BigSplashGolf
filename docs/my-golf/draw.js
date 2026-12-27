// Small building blocks: elements, words and charts. Everything a backup holds goes in as text or as numbers,
// never as HTML.

export function h(tag, props = {}, ...children) {
  const el = document.createElement(tag);
  for (const [k, v] of Object.entries(props)) {
    if (v === null || v === undefined || v === false) continue;
    if (k === 'class') el.className = v;
    else if (k === 'on') for (const [name, fn] of Object.entries(v)) el.addEventListener(name, fn);
    else if (k === 'css') for (const [name, x] of Object.entries(v)) el.style.setProperty(name, x);
    else if (k in el && k !== 'list' && k !== 'form') el[k] = v;
    else el.setAttribute(k, v === true ? '' : v);
  }
  el.append(...children.flat(3).filter(c => c !== null && c !== undefined && c !== false && c !== ''));
  return el;
}
export function svg(tag, attrs = {}, ...children) {
  const el = document.createElementNS('http://www.w3.org/2000/svg', tag);
  for (const [k, v] of Object.entries(attrs)) if (v !== null && v !== undefined) el.setAttribute(k, v);
  el.append(...children.flat(3).filter(c => c !== null && c !== undefined));
  return el;
}

// A labelled dropdown. options: [value, words]
export function dropdown(label, options, value, change, props = {}) {
  const s = h('select', { ...props, on: { change: () => change(s.value) } }, options.map(([v, words]) => h('option', { value: v }, words)));
  s.value = value;
  return h('label', { class: 'pick' }, h('span', {}, label), s);
}

// ---- words

const DATE = new Intl.DateTimeFormat(undefined, { day: 'numeric', month: 'short', year: 'numeric', timeZone: 'UTC' });
const SHORT = new Intl.DateTimeFormat(undefined, { day: 'numeric', month: 'short', timeZone: 'UTC' });
const TIME = new Intl.DateTimeFormat(undefined, { hour: 'numeric', minute: '2-digit', timeZone: 'UTC' });
const dated = (f, ms) => (Number.isFinite(ms) && Math.abs(ms) < 8.64e15 ? f.format(ms) : '');
export const date = ms => dated(DATE, ms);
export const shortDate = ms => dated(SHORT, ms);
export const time = ms => dated(TIME, ms);
export const plural = (n, one, many = `${one}s`) => `${n} ${n === 1 ? one : many}`;
export const toPar = d => (Math.abs(d) < 0.05 ? 'E' : `${d > 0 ? '+' : '−'}${Number.isInteger(d) ? Math.abs(d) : Math.abs(d).toFixed(1)}`);
export const signed = v => (Math.abs(v) < 0.05 ? '0.0' : `${v > 0 ? '+' : '−'}${Math.abs(v).toFixed(1)}`);
export const pct = (a, b) => (b ? `${Math.round(100 * a / b)}%` : '–');
export const leftRight = d => (Math.abs(d) < 0.05 ? '0.0°' : `${Math.abs(d).toFixed(1)}° ${d > 0 ? 'R' : 'L'}`);

// Distances and speeds as the player has them
export const units = {
  metric: false,
  value(m) { return this.metric ? m : m * 1.09361; },
  get name() { return this.metric ? 'm' : 'yd'; },
  distance(m) { return `${Math.round(this.value(m))} ${this.name}`; },
  short(m) { return this.metric ? `${m.toFixed(1)} m` : `${Math.round(m * 3.28084)} ft`; },   // (putts, and how close)
  height(m) { return this.metric ? `${Math.round(m)} m` : `${Math.round(m * 3.28084)} ft`; },
  speed(mph) { return this.metric ? `${Math.round(mph * 1.609344)} km/h` : `${Math.round(mph)} mph`; },
  side(m) { return Math.abs(m) < 0.5 ? 'straight' : `${this.distance(Math.abs(m))} ${m > 0 ? 'right' : 'left'}`; },
};

// ---- charts

function nice(lo, hi, want = 4, least = 0) {
  if (!(hi > lo)) { lo -= 1; hi += 1; }
  const raw = (hi - lo) / want, mag = 10 ** Math.floor(Math.log10(raw)), n = raw / mag;
  const step = Math.max((n < 1.5 ? 1 : n < 3 ? 2 : n < 7 ? 5 : 10) * mag, least);
  return { lo: Math.floor(lo / step) * step, hi: Math.ceil(hi / step) * step, step };
}

// Redrawn at the width it has, so its words stay the same size on a phone
function sized(box, draw) {
  let was = 0;
  new ResizeObserver(([e]) => { const w = Math.round(e.contentRect.width); if (w && w !== was) { was = w; draw(w); } }).observe(box);
  return box;
}

// Lines over the rounds. series: [{ name, values (null: none), cls, dots }]; fmt: a value as words
export function lineChart({ label, xs, series, fmt, height = 180, least = 0 }) {
  const values = series.flatMap(s => s.values).filter(v => v !== null);
  if (!values.length) return h('p', { class: 'none' }, 'Not enough rounds yet.');
  const { lo, hi, step } = nice(Math.min(...values), Math.max(...values), height > 150 ? 4 : 3, least);
  const box = h('div', { class: 'chart' }), tip = h('div', { class: 'tip', hidden: true });
  return sized(box, W => {
    const L = 40, R = 14, T = 10, B = 24, n = xs.length;
    const X = i => (n < 2 ? (L + W - R) / 2 : L + (W - L - R) * i / (n - 1)), Y = v => T + (height - T - B) * (hi - v) / (hi - lo);
    const g = svg('svg', { width: W, height, viewBox: `0 0 ${W} ${height}`, role: 'img', 'aria-label': label });
    for (let v = lo; v <= hi + step / 2; v += step) {
      g.append(svg('line', { x1: L, x2: W - R, y1: Y(v), y2: Y(v), class: 'grid' }), svg('text', { x: L - 8, y: Y(v) + 4, 'text-anchor': 'end' }, fmt(Math.abs(v) < 1e-9 ? 0 : v)));
    }
    const ends = n < 2 ? [0] : W < 420 || n < 5 ? [0, n - 1] : [0, Math.round((n - 1) / 2), n - 1];
    ends.forEach((i, k) => g.append(svg('text', { x: X(i), y: height - 5, 'text-anchor': n < 2 ? 'middle' : k === 0 ? 'start' : k === ends.length - 1 ? 'end' : 'middle' }, xs[i])));
    for (const s of series) {
      let d = '', pen = false;
      s.values.forEach((v, i) => { if (v === null) return; d += `${pen ? 'L' : 'M'}${X(i).toFixed(1)} ${Y(v).toFixed(1)}`; pen = true; });
      if (!s.dots || s.line) g.append(svg('path', { d, class: `line ${s.cls}` }));
      if (s.dots) s.values.forEach((v, i) => { if (v !== null) g.append(svg('circle', { cx: X(i), cy: Y(v), r: n > 60 ? 3 : 4, class: `dot ${s.cls}` })); });
    }
    const cross = svg('line', { y1: T, y2: height - B, class: 'cross', visibility: 'hidden' });
    g.append(cross);
    const show = e => {
      const i = Math.max(0, Math.min(n - 1, Math.round((e.clientX - g.getBoundingClientRect().left - L) / Math.max(1, W - L - R) * (n - 1))));
      cross.setAttribute('x1', X(i)); cross.setAttribute('x2', X(i)); cross.setAttribute('visibility', 'visible');
      tip.replaceChildren(h('b', {}, xs[i]), ...series.filter(s => s.values[i] !== null).map(s => h('span', {}, `${s.name}: ${fmt(s.values[i])}`)));
      tip.hidden = false;
      tip.style.left = `${Math.max(0, Math.min(W - tip.offsetWidth, X(i) - tip.offsetWidth / 2))}px`;
    };
    const hide = () => { cross.setAttribute('visibility', 'hidden'); tip.hidden = true; };
    g.addEventListener('pointermove', show);
    g.addEventListener('pointerdown', show);
    g.addEventListener('pointerleave', hide);
    box.replaceChildren(g, tip);
  });
}

export const legend = items => h('ul', { class: 'legend' }, items.map(([cls, words]) => h('li', {}, h('i', { class: cls }), words)));

// Bars across, from nothing: rows [{ name, value, words, cls, lo, hi }]. lo and hi: a line for its spread
export function bars(rows, { min, max } = {}) {
  const all = rows.flatMap(r => [r.value, r.lo ?? r.value, r.hi ?? r.value]);
  const lo = min ?? Math.min(0, ...all), hi = max ?? Math.max(0, ...all), at = v => `${100 * (Math.max(lo, Math.min(hi, v)) - lo) / (hi - lo || 1)}%`;
  const wide = (a, b) => `${100 * Math.abs(Math.max(lo, Math.min(hi, b)) - Math.max(lo, Math.min(hi, a))) / (hi - lo || 1)}%`;
  return h('ul', { class: 'bars' }, rows.map(r => h('li', {},
    h('span', { class: 'bar-name' }, r.name), h('span', { class: 'bar-words' }, r.words),
    h('span', { class: 'track', 'aria-hidden': 'true' },
      lo < 0 && h('i', { class: 'zero', css: { left: at(0) } }),
      h('i', { class: `fill ${r.cls ?? ''}`, css: { left: at(Math.min(0, r.value)), width: wide(0, r.value) } }),
      r.lo !== undefined && h('i', { class: 'range', css: { left: at(r.lo), width: wide(r.lo, r.hi) } })))));
}

// One bar in parts, each as wide as its share: [name, count, cls]
export function parts(list) {
  const sum = list.reduce((n, x) => n + x[1], 0), some = list.filter(x => x[1]);
  return h('div', {},
    h('div', { class: 'parts', 'aria-hidden': 'true' }, some.map(([, n, cls]) => h('i', { class: cls, css: { 'flex-grow': n } }))),
    legend(some.map(([name, n, cls]) => [cls, `${name} ${pct(n, sum)} (${n})`])));
}

// A table that scrolls across by itself on a phone. cells: words or elements; the first of a row names it
export function table(caption, head, rows, cls = '') {
  return h('div', { class: 'scroll', tabIndex: 0, role: 'region', 'aria-label': caption },
    h('table', { class: cls }, h('thead', {}, h('tr', {}, head.map(c => h('th', { scope: 'col' }, c)))),
      h('tbody', {}, rows.map(r => h('tr', {}, r.map((c, i) => (c instanceof HTMLTableCellElement ? c : h(i ? 'td' : 'th', i ? {} : { scope: 'row' }, c))))))));
}
