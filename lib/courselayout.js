// A layout for a course the map has nothing of but its boundary: its holes (line, par, index) and the
// outlines of their greens, fairways, tees and bunkers, marked on the aerial photo by the player's AI
// assistant with a scorecard beside it, and moved onto the edges that show there (lib/photoedge.js).
// lib/builder.js lays the course out from it as it would from the map's own holes. It's kept beside the
// course as <id>.layout.json, so updating the course lays it out the same way again.
//
// { version: 1, scorecard: 'where the card came from',
//   holes: [{ number, par, index, card: yards, line: [[lat, lon], ..] tee to green, doubt: 'why' }],
//   shapes: { green|fairway|tee|bunker|water: [{ hole: number, sure: 0-1, pts: [[lat, lon], ..] }] } }

import fs from 'node:fs';
import path from 'node:path';

const KINDS = ['green', 'fairway', 'tee', 'bunker', 'water'];
const place = (p) => Array.isArray(p) && Number.isFinite(p[0]) && Number.isFinite(p[1]) && Math.abs(p[0]) <= 90 && Math.abs(p[1]) <= 180;
const whole = (v, a, b) => (Number.isInteger(v) && v >= a && v <= b ? v : null);

// The layout with anything unusable left out, or an error saying what stops it being built
export function checkLayout(l) {
  if (!l || typeof l !== 'object' || !Array.isArray(l.holes)) throw new Error('The layout has no holes');
  const seen = new Set();
  const holes = l.holes.slice(0, 36).map((h) => {
    const number = whole(h?.number, 1, 36);
    if (!number) throw new Error('A hole in the layout has no number');
    if (seen.has(number)) throw new Error(`The layout has hole ${number} twice`);
    seen.add(number);
    const line = (Array.isArray(h.line) ? h.line : []).filter(place).slice(0, 12).map((p) => [p[0], p[1]]);
    if (line.length < 2) throw new Error(`Hole ${number} of the layout has no line from tee to green`);
    return {
      number, par: whole(h.par, 3, 6), index: whole(h.index, 1, 36), card: whole(h.card, 30, 900), line,
      ...(h.doubt ? { doubt: String(h.doubt).slice(0, 200) } : {}),
    };
  }).sort((a, b) => a.number - b.number);
  if (!holes.length) throw new Error('The layout has no holes');
  const shapes = {};
  for (const k of KINDS) {
    shapes[k] = (Array.isArray(l.shapes?.[k]) ? l.shapes[k] : []).slice(0, 400)
      .map((s) => ({ hole: seen.has(s?.hole) ? s.hole : null, sure: Math.max(0, Math.min(1, Number(s?.sure) || 0)), pts: (Array.isArray(s?.pts) ? s.pts : []).filter(place).slice(0, 1500).map((p) => [p[0], p[1]]) }))
      .filter((s) => s.pts.length >= 3);
  }
  return { version: 1, ...(l.scorecard ? { scorecard: String(l.scorecard).slice(0, 300) } : {}), holes, shapes };
}

export const layoutFile = (dir) => path.join(dir, `${path.basename(dir)}.layout.json`);
// The one kept beside a course, or null (none, or one that can't be read: the course is then built from the map)
export function readLayout(dir) {
  try { return checkLayout(JSON.parse(fs.readFileSync(layoutFile(dir), 'utf8'))); } catch { return null; }
}
export const saveLayout = (dir, layout) => fs.writeFileSync(layoutFile(dir), JSON.stringify(layout));

// Its holes as the map's would be (lib/builder.js holeLines), in course space
export const layoutLines = (layout, frame) => layout.holes.map((h) => ({
  ref: String(h.number), par: h.par, handicap: h.index, group: '', name: '', pts: h.line.map((p) => frame.toEN(p[0], p[1])),
}));

// Its outlines as features of the course, marked as from the photo so the course editor lists them to look over
export const layoutShapes = (layout, frame) => Object.fromEntries(KINDS.map((k) => [k, layout.shapes[k].map((s) => ({
  hole: false, src: 'photo', conf: s.sure, ...(s.hole ? { forHole: s.hole } : {}), pts: s.pts.map((p) => frame.toEN(p[0], p[1]).map((v) => Math.round(v * 100) / 100)),
}))]));
