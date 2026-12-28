// The ground of a course built on its sharer's own terrain files (lib/terrainfiles.js), carried in the
// shared .otgcourse file as real.heights. Another PC could only download the public heights, and the
// ground wouldn't match; every other course is still shared without its heights.
//
// { v: 1, minX, minZ, cell, nx, nz, data }: the .real.json's grid in whole millimetres, each as its
// difference from what its west, north and north-west neighbours suggest, zigzagged to an unsigned 32 bits,
// kept as four planes (every number's low byte, then the next...), zlib, base64. 0.5 to 1.5 MB a course.
// The game writes it (OTGCourseFile.cpp, CourseFileHeights); packHeights here is the same for the tests.

import zlib from 'node:zlib';

const MOST = 40e6;   // heights in a grid: past any course's

// Were a course's heights the player's own? (real: its .real.json. The start of ownTerrain's `source`)
export const isOwnTerrain = (real) => /^Your own terrain file/.test(String(real?.source?.elevation || ''));

export function packHeights(grid) {
  const { minX, minZ, cell, nx, nz } = grid, n = nx * nz;
  const h = new Float32Array(new Uint8Array(Buffer.from(grid.heights, 'base64')).buffer);
  const q = Int32Array.from(h, (v) => Math.round(v * 1000)), out = Buffer.alloc(n * 4);
  for (let k = 0; k < n; k++) {
    const e = (q[k] - guess(q, k, nx)) | 0, z = ((e << 1) ^ (e >> 31)) >>> 0;
    for (let c = 0; c < 4; c++) out[c * n + k] = z >>> (8 * c);
  }
  return { v: 1, minX, minZ, cell, nx, nz, data: zlib.deflateSync(out).toString('base64') };
}

// The .real.json's grid back again. Throws when it isn't right.
export function unpackHeights(p) {
  const bad = () => new Error("the shared heights can't be read");
  if (p?.v !== 1 || ![p.minX, p.minZ, p.cell].every(Number.isFinite) || !(p.cell > 0) || typeof p.data !== 'string') throw bad();
  const { minX, minZ, cell, nx, nz } = p, n = nx * nz;
  if (!Number.isInteger(nx) || !Number.isInteger(nz) || nx < 2 || nz < 2 || n > MOST) throw bad();
  let b;
  try { b = zlib.inflateSync(Buffer.from(p.data, 'base64'), { maxOutputLength: n * 4 }); } catch { throw bad(); }
  if (b.length !== n * 4) throw bad();
  const q = new Int32Array(n), h = new Float32Array(n);
  for (let k = 0; k < n; k++) {
    const z = (b[k] | (b[n + k] << 8) | (b[2 * n + k] << 16) | (b[3 * n + k] << 24)) >>> 0;
    q[k] = guess(q, k, nx) + ((z >>> 1) ^ -(z & 1));
    h[k] = q[k] / 1000;
  }
  return { minX, minZ, cell, nx, nz, heights: Buffer.from(h.buffer).toString('base64') };
}

function guess(q, k, nx) {
  const west = k % nx > 0, north = k >= nx;
  return west && north ? q[k - 1] + q[k - nx] - q[k - nx - 1] : west ? q[k - 1] : north ? q[k - nx] : 0;
}

// A course's grid as terrain to build from, shaped as ownTerrain's. geo: the .real.json's (latitude and
// longitude from x and z); altitudeM: how high the grid's 0 is; source: said to be where it's from.
export function gridTerrain(grid, geo, altitudeM, source) {
  const { minX, minZ, cell, nx, nz } = grid;
  const h = new Float32Array(new Uint8Array(Buffer.from(grid.heights, 'base64')).buffer);
  const [a0, a1, a2] = geo.lat, [b0, b1, b2] = geo.lon, det = a1 * b2 - a2 * b1;
  const at = (lat, lon) => {
    const u = lat - a0, v = lon - b0;
    return [((u * b2 - v * a2) / det - minX) / cell, ((v * a1 - u * b1) / det - minZ) / cell];
  };
  const EDGE = 0.01;   // (of a cell: its outermost heights are in it, whatever the rounding)
  return {
    id: 'own', shared: true, source, resolution: cell, coverageOf(want) {
      let got = 0;
      for (let j = 0; j <= 40; j++) for (let i = 0; i <= 40; i++) if (Number.isFinite(this.sample(want.minLat + (j / 40) * (want.maxLat - want.minLat), want.minLon + (i / 40) * (want.maxLon - want.minLon)))) got++;
      return got / 1681;
    },
    inside: (lat, lon) => { const [x, z] = at(lat, lon); return Math.min(x, nx - 1 - x, z, nz - 1 - z) * cell; },
    sample: (lat, lon) => {
      const [x, z] = at(lat, lon);
      if (!(x >= -EDGE && z >= -EDGE && x <= nx - 1 + EDGE && z <= nz - 1 + EDGE)) return NaN;
      const i = Math.max(0, Math.min(nx - 2, Math.floor(x))), j = Math.max(0, Math.min(nz - 2, Math.floor(z)));
      const u = Math.max(0, Math.min(1, x - i)), v = Math.max(0, Math.min(1, z - j)), k = j * nx + i;
      return altitudeM + (h[k] * (1 - u) + h[k + 1] * u) * (1 - v) + (h[k + nx] * (1 - u) + h[k + nx + 1] * u) * v;
    },
  };
}
