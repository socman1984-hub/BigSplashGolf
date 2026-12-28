// A shared course's ground (lib/sharedheights.js): packed and unpacked to the millimetre, sampled as the
// terrain to build from, and used by fetchElevation in place of a download.
//   node test/sharedheights-test.js

import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'otg-shared-'));
process.env.OTG_DATA_DIR = dir;
const { isOwnTerrain, packHeights, unpackHeights, gridTerrain } = await import('../lib/sharedheights.js');
const { fetchElevation, buildGrid } = await import('../lib/realdata.js');

try {
  assert.ok(isOwnTerrain({ source: { elevation: 'Your own terrain file (a.tif)' } }));
  assert.ok(isOwnTerrain({ source: { elevation: 'Your own terrain files (a.tif, b.tif); elsewhere USGS' } }));
  for (const r of [null, {}, { source: { elevation: 'USGS 3D Elevation Program (3DEP) 1 m lidar, public domain' } }]) assert.ok(!isOwnTerrain(r));

  // hills, with a cliff and ground below the course's 0
  const box = { minX: -200, minZ: -120, maxX: 160, maxZ: 140, cell: 2 };
  const land = (x, z) => 12 * Math.sin(x / 37) + 5 * Math.cos(z / 11) + (x > 50 ? 90 : 0) - 3;
  const grid = buildGrid(box, land);
  const f32 = (g) => new Float32Array(new Uint8Array(Buffer.from(g.heights, 'base64')).buffer);
  const packed = JSON.parse(JSON.stringify(packHeights(grid))), back = unpackHeights(packed);
  assert.deepEqual({ ...back, heights: 0 }, { ...grid, heights: 0 });
  const a = f32(grid), b = f32(back);
  assert.ok(a.every((v, i) => Math.abs(v - b[i]) <= 0.00051), 'to the millimetre');
  assert.ok(packed.data.length < grid.heights.length * 0.6, 'smaller');

  for (const p of [{ ...packed, v: 2 }, { ...packed, nx: packed.nx + 1 }, { ...packed, nx: 1e9 }, { ...packed, data: packed.data.slice(0, 100) }, { ...packed, data: 'junk' }, { ...packed, cell: null }, null])
    assert.throws(() => unpackHeights(p), /can't be read/);

  // sampled where it is on the earth
  const mLat = 111132.92, mLon = 80000, geo = { lat: [43.78, 0, 1 / mLat], lon: [-79.74, 1 / mLon, 0] };
  const ll = (x, z) => [geo.lat[0] + z / mLat, geo.lon[0] + x / mLon];
  const t = gridTerrain(back, geo, 250, 'Your own terrain file (a.tif)');
  for (const [x, z] of [[-200, -120], [160, 140], [0, 0], [-34, 88]]) assert.ok(Math.abs(t.sample(...ll(x, z)) - 250 - land(x, z)) < 0.002, `${x}, ${z}`);
  assert.ok(Number.isNaN(t.sample(...ll(-203, 0))) && Number.isNaN(t.sample(...ll(0, 143))));
  assert.ok(Math.abs(t.inside(...ll(-190, 0)) - 10) < 0.01);

  // a build of the same area: that ground alone, nothing downloaded
  const [la0, lo0] = ll(box.minX, box.minZ), [la1, lo1] = ll(box.maxX, box.maxZ);
  globalThis.fetch = () => { throw new Error('nothing should be downloaded'); };
  const e = await fetchElevation({ minLat: la0, maxLat: la1, minLon: lo0, maxLon: lo1 }, () => {}, t);
  assert.ok(e.shared && isOwnTerrain({ source: { elevation: e.source } }));
  const again = f32(buildGrid(box, (x, z) => e.sample(...ll(x, z)) - 250));
  assert.ok(again.every((v, i) => Math.abs(v - b[i]) < 0.0005), 'the same grid built again');
  console.log('shared heights: ok');
} finally { fs.rmSync(dir, { recursive: true, force: true }); }
