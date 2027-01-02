// What a player puts down by hand in the course editor, as it's kept in a course's real.json:
// only well-formed entries, positions in metres to the centimetre.

const fin = (v) => Number.isFinite(+v) && v !== null && Math.abs(+v) < 1e5;
const r2 = (v) => Math.round(+v * 100) / 100;
const PLANTS = new Set(['flowers', 'spikes', 'grass', 'shrub', 'blossom']);   // (the game's FOTGBed::Mesh)
export const MAX_PLANTS = 20000;   // (on a course: FOTGCourseSource::MaxPlants)

// Planting: groups of one kind, [{ plant, colors: ["#rrggbb"], pts: [[x, z, size across, which colour]], mine? }].
// mine: planted by hand in the editor, so added to there. The assistant's groups (lib/coursemcp.js
// setPlants) come back exactly as they were, key for key: it finds them again by that to take them out.
export function cleanBeds(list) {
  const out = [];
  let left = MAX_PLANTS;
  for (const b of list) {
    if (!PLANTS.has(b?.plant) || !Array.isArray(b.pts) || !Array.isArray(b.colors)) continue;
    const colors = b.colors.filter((c) => /^#[0-9a-f]{6}$/i.test(c)).slice(0, 5).map((c) => c.toLowerCase());
    if (!colors.length) continue;
    const pts = b.pts.filter((p) => Array.isArray(p) && fin(p[0]) && fin(p[1]) && fin(p[2]) && p[2] > 0).slice(0, left)
      .map((p) => [r2(p[0]), r2(p[1]), r2(Math.min(3, Math.max(0.2, p[2]))), Math.min(colors.length - 1, Math.max(0, Math.trunc(+p[3]) || 0))]);
    if (!pts.length) continue;
    left -= pts.length;
    out.push({ plant: b.plant, colors, pts, ...(b.mine ? { mine: true } : {}) });
  }
  return out;
}

// Brush and eraser strokes: [{ pts: [[x, z]], r, clear? }]
export function cleanStrokes(list, max) {
  return list.filter((a) => Array.isArray(a?.pts) && a.pts.length >= 1 && a.pts.length <= 20000 && a.pts.every((p) => fin(p?.[0]) && fin(p?.[1])) && fin(a.r) && a.r > 0 && a.r <= 50).slice(0, max)
    .map((a) => ({ pts: a.pts.map((p) => [r2(p[0]), r2(p[1])]), r: r2(a.r), ...(a.clear ? { clear: true } : {}) }));
}
