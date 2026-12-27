// Grass for the rough: tufts of curved, tapering blades drawn as instanced meshes, and a material
// that lights both faces of a blade alike and sways the tips in the wind.
// A tuft is built about 1 unit tall; each instance scales it to its real height.

import * as THREE from 'three/webgpu';
import { normalViewGeometry, float, vec3, sin, cos, time, instanceIndex, positionLocal, uniform, attribute } from 'three/tsl';
import { look, underCloud } from './look.js';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';

// Wind speed (m/s) the grass sways in; set from the weather
export const grassWind = uniform(0);

const rnd = ([a, b]) => a + Math.random() * (b - a);

// One tuft: `blades` blades rising from a small clump, each bending over in its own direction.
// Sizes are relative to the tuft's height: spread = clump radius, width = blade width at the base.
export function tuftGeometry({ blades = 9, spread = 0.3, lean = [0.15, 0.55], height = [0.55, 1.05], width = [0.05, 0.09], dry = 0.15 } = {}) {
  const parts = [];
  for (let i = 0; i < blades; i++) {
    const a = (i / blades) * Math.PI * 2 + Math.random() * 0.8;
    const rr = Math.sqrt(Math.random()) * spread;
    const bx = Math.cos(a) * rr, bz = Math.sin(a) * rr;
    // Mostly bending away from the middle of the clump, some across it
    const d = a + (Math.random() - 0.5) * 1.4, dx = Math.cos(d), dz = Math.sin(d);
    const L = rnd(lean), H = rnd(height), W = rnd(width);
    // Point along the blade (t = 0 root, 1 tip): the bend grows towards the tip, which droops a little
    const at = (t, side) => {
      const w = W * (1 - t) ** 0.8 * side * 0.5;
      return [bx + dx * L * t * t - dz * w, H * t * (1 - 0.2 * L * t), bz + dz * L * t * t + dx * w];
    };
    const b0 = at(0, -1), b1 = at(0, 1), m0 = at(0.55, -1), m1 = at(0.55, 1), tip = at(1, 0);
    const pos = [...b0, ...b1, ...m1, ...b0, ...m1, ...m0, ...m0, ...m1, ...tip];
    // Shaded at the root (inside the clump), lighter towards the tip; some blades dried at the tips
    const v = 0.9 + Math.random() * 0.2, isDry = Math.random() < dry;
    const root = [0.42 * v, 0.45 * v, 0.38 * v], mid = [0.82 * v, 0.86 * v, 0.76 * v];
    const top = isDry ? [1.2, 1.08, 0.72] : [1.05 * v, 1.1 * v, 0.95 * v];
    const col = [...root, ...root, ...mid, ...root, ...mid, ...mid, ...mid, ...mid, ...top];
    // Normals mostly up (as for a lawn), tilted towards the way the blade bends
    const n = new THREE.Vector3(dx * 0.35, 1, dz * 0.35).normalize();
    const nor = []; for (let k = 0; k < 9; k++) nor.push(n.x, n.y, n.z);
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
    g.setAttribute('normal', new THREE.Float32BufferAttribute(nor, 3));
    g.setAttribute('color', new THREE.Float32BufferAttribute(col, 3));
    parts.push(g);
  }
  return addBend(mergeGeometries(parts));
}

// A few rushes about 1 unit tall, as the Unreal game's banks have them: bare stalks, each with a small brown
// head hanging from its top
export function rushGeometry(stalks = 8) {
  const pos = [], col = [];
  const tri = (a, b, c, k) => { pos.push(...a, ...b, ...c); col.push(...k, ...k, ...k); };
  for (let i = 0; i < stalks; i++) {
    const a = Math.random() * 6.283, r = Math.sqrt(Math.random()) * 0.2, x = Math.cos(a) * r, z = Math.sin(a) * r;
    const H = 0.7 + Math.random() * 0.35, lean = 0.04 + Math.random() * 0.16, lx = Math.cos(a) * lean, lz = Math.sin(a) * lean, w = 0.0026;
    const green = [0.2, 0.21, 0.09], tx = x + lx, tz = z + lz;
    for (const [ux, uz] of [[w, 0], [0, w]]) {
      tri([x - ux, 0, z - uz], [x + ux, 0, z + uz], [tx + ux, H, tz + uz], green);
      tri([x - ux, 0, z - uz], [tx + ux, H, tz + uz], [tx - ux, H, tz - uz], green);
    }
    for (let k = 0; k < 3; k++) {
      const d = a + k * 2.1 + Math.random() * 0.8, dx = Math.cos(d), dz = Math.sin(d), v = 0.85 + Math.random() * 0.3, L = 0.05 + Math.random() * 0.03;
      tri([tx, H + 0.01, tz], [tx + dx * L * 0.7 - dz * 0.013, H - L * 0.6, tz + dz * L * 0.7 + dx * 0.013], [tx + dx * L, H - L * 1.3, tz + dz * L], [0.24 * v, 0.13 * v, 0.06 * v]);
    }
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
  g.setAttribute('normal', new THREE.Float32BufferAttribute(pos.map((_, i) => (i % 3 === 1 ? 1 : 0)), 3));
  g.setAttribute('color', new THREE.Float32BufferAttribute(col, 3));
  return addBend(g);
}

// A clump of reeds about 1 unit tall: long, narrow, nearly upright blades, coloured as they are
// (the instance colour only varies the shade). With cattails, a few bare stalks carry the brown
// seed heads above the leaves.
export function reedGeometry({ blades = 12, cattails = 0 } = {}) {
  const parts = [];
  const add = (pos, col) => {
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
    g.setAttribute('color', new THREE.Float32BufferAttribute(col, 3));
    parts.push(g);
  };
  for (let i = 0; i < blades; i++) {
    const a = Math.random() * Math.PI * 2, rr = Math.sqrt(Math.random()) * 0.12;
    const bx = Math.cos(a) * rr, bz = Math.sin(a) * rr;
    const d = a + (Math.random() - 0.5), dx = Math.cos(d), dz = Math.sin(d);
    const H = 0.6 + Math.random() * 0.4, L = 0.04 + Math.random() * 0.14, W = 0.018 + Math.random() * 0.01;
    const at = (t, side) => {
      const w = W * (1 - t) ** 0.7 * side * 0.5;
      return [bx + dx * L * t * t - dz * w, H * t, bz + dz * L * t * t + dx * w];
    };
    const b0 = at(0, -1), b1 = at(0, 1), m0 = at(0.6, -1), m1 = at(0.6, 1), tip = at(1, 0);
    // Pale where it comes out of the water, green up the blade, some tips browned
    const g = 0.85 + Math.random() * 0.25, low = [0.42 * g, 0.44 * g, 0.28 * g], mid = [0.3 * g, 0.42 * g, 0.16 * g];
    const top = Math.random() < 0.25 ? [0.55, 0.48, 0.28] : [0.36 * g, 0.48 * g, 0.18 * g];
    add([...b0, ...b1, ...m1, ...b0, ...m1, ...m0, ...m0, ...m1, ...tip], [...low, ...low, ...mid, ...low, ...mid, ...mid, ...mid, ...mid, ...top]);
  }
  for (let i = 0; i < cattails; i++) {
    // Stalk (a thin upright strip, crossed so it shows from every side) and a brown head on top
    const bx = (Math.random() - 0.5) * 0.12, bz = (Math.random() - 0.5) * 0.12, H = 1 + Math.random() * 0.25;
    const lean = [(Math.random() - 0.5) * 0.06, (Math.random() - 0.5) * 0.06];
    const stalk = [0.32, 0.38, 0.2];
    for (const [ux, uz] of [[1, 0], [0, 1]]) {
      const w = 0.006;
      const p = (y, s) => [bx + lean[0] * y + ux * w * s, y, bz + lean[1] * y + uz * w * s];
      add([...p(0, -1), ...p(0, 1), ...p(H, 1), ...p(0, -1), ...p(H, 1), ...p(H, -1)], [...stalk, ...stalk, ...stalk, ...stalk, ...stalk, ...stalk]);
    }
    const head = new THREE.CylinderGeometry(0.018, 0.018, 0.14, 6, 1).toNonIndexed();
    head.translate(bx + lean[0] * (H - 0.12), H - 0.12, bz + lean[1] * (H - 0.12));
    head.deleteAttribute('uv'); head.deleteAttribute('normal');
    const brown = [0.3, 0.17, 0.08], hc = [];
    for (let k = 0; k < head.attributes.position.count; k++) hc.push(...brown);
    head.setAttribute('color', new THREE.Float32BufferAttribute(hc, 3));
    parts.push(head);
  }
  const geo = addBend(mergeGeometries(parts));
  geo.computeVertexNormals();
  return geo;
}

// How much each vertex moves in the wind: 0 at the roots, 1 at the tallest tips (height²)
export function addBend(geo) {
  const pos = geo.attributes.position, bend = new Float32Array(pos.count);
  let top = 1e-6;
  for (let i = 0; i < pos.count; i++) top = Math.max(top, pos.getY(i));
  for (let i = 0; i < pos.count; i++) bend[i] = (Math.max(0, pos.getY(i)) / top) ** 2;
  geo.setAttribute('bend', new THREE.Float32BufferAttribute(bend, 1));
  return geo;
}

// An instanced mesh of tufts with its per-tuft colours in place from the start (a mesh first drawn
// without them, e.g. while empty, keeps a shader that ignores them and shows bare grey-white blades)
// Room for at least this many copies in instanced meshes that come in hundreds (trees, shrubs,
// distant grass): with fewer, three.js keeps their positions in a buffer written into the shader
// itself, so every such mesh needs its own copy of the shader compiled - some 500 of them, half a
// minute of "Preparing graphics". With more they share one. (Costs about 65 kB a mesh.)
export const SHARED_INSTANCES = 1025;

export function grassMesh(geo, mat, count) {
  const mesh = new THREE.InstancedMesh(geo, mat, count);
  mesh.instanceColor = new THREE.InstancedBufferAttribute(new Float32Array(count * 3), 3);
  mesh.receiveShadow = true;
  // (layer 1: drawn by the camera, not into the pond reflections, where it's never noticed but
  // would cost a second full drawing of every blade)
  mesh.layers.set(1);
  return mesh;
}

// sway: how far (m) the tips move in calm air; geometry needs a `bend` attribute (addBend).
// place(p): optional, moves each vertex (in the scene) before it sways
export function grassMaterial({ sway = 0.006, place = null } = {}) {
  const m = new THREE.MeshStandardNodeMaterial({ vertexColors: true, side: THREE.DoubleSide, roughness: 1, metalness: 0 });
  m.envMapIntensity = 0.35; // (reflecting more sky turns the blades blue-green against the ground)
  // (three.js turns a normal round on the back of a face: blades seen from behind were lit as if
  // they faced the ground, and stood out nearly black)
  if (look.on) { m.normalNode = normalViewGeometry; m.colorNode = underCloud; }
  // Sway: gusts roll across the grass as waves (by position; three.js has already placed each tuft
  // in the scene when positionNode runs, so positionLocal is in metres), plus a little of each
  // tuft's own rhythm. Further and faster in wind.
  const p = place ? place(positionLocal) : positionLocal;
  const own = float(instanceIndex).mul(1.618).fract().mul(1.5);
  const t = time.mul(grassWind.mul(0.12).add(1.2)).add(p.x.mul(0.35)).add(p.z.mul(0.27)).add(own);
  const amp = grassWind.mul(0.35).add(1).min(4).mul(sway);
  m.positionNode = p.add(vec3(sin(t), 0, cos(t.mul(0.83).add(1.3))).mul(attribute('bend', 'float').mul(amp)));
  return m;
}

// Tall unmown grass ("native" areas), about 1 unit tall like a tuft, in four kinds so an area
// reads as a natural mix rather than one clump repeated:
//   bunch  - a dense fountain of fine arching blades (fescue)
//   seed   - finer blades with taller bare stalks carrying pale seed heads
//   leafy  - fewer, broader, greener blades
//   lodged - blades flattened over by wind and rain, low and spreading
// lite: fewer blades, for the far reaches of an area
export const NATIVE_KINDS = ['bunch', 'seed', 'leafy', 'lodged'];
export function nativeClumpGeometry(kind, lite = false) {
  const geo = clumpGeometry(kind, lite);
  // (the newer look: darker down in the clump, brighter at the tips, so clumps stand apart)
  if (look.on && kind !== 'flower') { const a = geo.attributes.color.array; for (let i = 0; i < a.length; i++) a[i] = a[i] ** 1.8 * 1.25; }
  return geo;
}
function clumpGeometry(kind, lite) {
  // (the newer look: finer blades, more of them, so an area reads as grass, not leaves)
  const thin = look.on ? 0.5 : 1, wide = (a, b) => [a * thin, b * thin];
  const k = (lite ? 0.45 : 1) * (look.on ? 1.35 : 1), n = (b) => Math.max(5, Math.round(b * k));
  const strip = (x0, z0, lx, lz, H, w, colBase, colTop) => {
    // a thin upright stalk as two crossed strips, so it shows from every side
    const parts = [];
    for (const [ux, uz] of [[1, 0], [0, 1]]) {
      const p = (y, s) => [x0 + lx * y + ux * w * s, y, z0 + lz * y + uz * w * s];
      const g = new THREE.BufferGeometry();
      g.setAttribute('position', new THREE.Float32BufferAttribute([...p(0, -1), ...p(0, 1), ...p(H, 1), ...p(0, -1), ...p(H, 1), ...p(H, -1)], 3));
      g.setAttribute('normal', new THREE.Float32BufferAttribute([0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0], 3));
      g.setAttribute('color', new THREE.Float32BufferAttribute([...colBase, ...colBase, ...colTop, ...colBase, ...colTop, ...colTop], 3));
      parts.push(g);
    }
    return parts;
  };
  // (a seed head that tapers to a point at both ends, as two crossed diamonds)
  const spike = (x0, z0, lx, lz, H, w) => [[1, 0], [0, 1]].map(([ux, uz]) => {
    const p = (t, s) => [x0 + lx * H * t + ux * w * s, H * t, z0 + lz * H * t + uz * w * s];
    const g = new THREE.BufferGeometry(), low = [1.0, 0.92, 0.7], high = [1.2, 1.1, 0.85];
    g.setAttribute('position', new THREE.Float32BufferAttribute([...p(0, 0), ...p(0.4, -1), ...p(0.4, 1), ...p(0.4, -1), ...p(1, 0), ...p(0.4, 1)], 3));
    g.setAttribute('normal', new THREE.Float32BufferAttribute([0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0], 3));
    g.setAttribute('color', new THREE.Float32BufferAttribute([...low, ...low, ...low, ...low, ...high, ...low], 3));
    return g;
  });
  // (wildflowers: low feathery leaves in their own green, and small round heads on thin stalks. The
  // clump's colour only tints them, so it should be near white)
  if (kind === 'flower') {
    const leaves = tuftGeometry({ blades: n(12), spread: 0.3, lean: [0.2, 0.6], height: [0.2, 0.5], width: [0.02, 0.035], dry: 0 }), c = leaves.attributes.color;
    for (let i = 0; i < c.count; i++) c.setXYZ(i, c.getX(i) * 0.3, c.getY(i) * 0.4, c.getZ(i) * 0.15);
    leaves.deleteAttribute('bend');
    const parts = [leaves];
    for (let i = 0; i < n(5); i++) {
      const a = Math.random() * 6.283, r = Math.sqrt(Math.random()) * 0.28, H = 0.6 + Math.random() * 0.4;
      const x0 = Math.cos(a) * r, z0 = Math.sin(a) * r, lx = (Math.random() - 0.5) * 0.25, lz = (Math.random() - 0.5) * 0.25;
      parts.push(...strip(x0, z0, lx, lz, H, 0.002, [0.13, 0.19, 0.06], [0.2, 0.28, 0.1]));
      const head = new THREE.OctahedronGeometry(0.017 + Math.random() * 0.009).scale(1, 1.7, 1).translate(x0 + lx * H, H, z0 + lz * H);
      head.deleteAttribute('uv');
      const p = head.attributes.position, col = [], nor = [];
      for (let k = 0; k < p.count; k++) { const w = p.getY(k) < H - 0.002 ? 0.55 : 0.9; col.push(w, w, w); nor.push(0, 1, 0); }
      head.setAttribute('color', new THREE.Float32BufferAttribute(col, 3)); head.setAttribute('normal', new THREE.Float32BufferAttribute(nor, 3));
      parts.push(head);
    }
    return addBend(mergeGeometries(parts));
  }
  if (kind === 'bunch') return tuftGeometry({ blades: n(20), spread: 0.32, lean: [0.25, 0.7], height: [0.6, 1.0], width: wide(0.022, 0.036), dry: 0.45 });
  if (kind === 'leafy') return tuftGeometry({ blades: n(12), spread: 0.28, lean: [0.3, 0.75], height: [0.5, 0.85], width: wide(0.05, 0.08), dry: 0.08 });
  if (kind === 'lodged') return tuftGeometry({ blades: n(17), spread: 0.45, lean: [0.8, 1.3], height: [0.35, 0.65], width: wide(0.028, 0.045), dry: 0.55 });
  // seed: a tuft of fine blades, plus stalks standing above it with seed heads
  const base = tuftGeometry({ blades: n(12), spread: 0.25, lean: [0.15, 0.5], height: [0.5, 0.8], width: wide(0.02, 0.032), dry: 0.4 });
  base.deleteAttribute('bend');
  const parts = [base];
  for (let i = 0; i < n(7); i++) {
    const a = Math.random() * Math.PI * 2, r = Math.random() * 0.18, H = 0.95 + Math.random() * 0.35;
    const lx = Math.cos(a) * (0.05 + Math.random() * 0.12), lz = Math.sin(a) * (0.05 + Math.random() * 0.12);
    const x0 = Math.cos(a) * r, z0 = Math.sin(a) * r;
    parts.push(...strip(x0, z0, lx, lz, H, look.on ? 0.0022 : 0.006, [0.55, 0.55, 0.42], [1.05, 0.98, 0.72]));
    // the seed head: a slim spike at the top of the stalk, paler and wider than the stalk
    const head = look.on ? spike(x0 + lx * H, z0 + lz * H, lx * 0.6, lz * 0.6, 0.14 + Math.random() * 0.08, 0.007)
      : strip(x0 + lx * H, z0 + lz * H, lx * 0.6, lz * 0.6, 0.12 + Math.random() * 0.06, 0.016, [1.15, 1.05, 0.75], [1.3, 1.18, 0.85]);
    for (const g of head) g.translate(0, H - 0.02, 0);
    parts.push(...head);
  }
  return addBend(mergeGeometries(parts));
}
