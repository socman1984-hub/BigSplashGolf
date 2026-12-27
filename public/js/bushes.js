// The newer look's undergrowth (look.js): bushes under the trees wherever a few of them stand
// together, by the Unreal game's rule (OTGCourseTrees.cpp MakeWoods, BuildBushes) - half of
// them low (1.5 to 3 m), half tall (3 to 5.5 m), in patches, thinning at the woods' edge.
// Only drawn: the ball doesn't meet them, and the Unreal game's export never sees them.
import * as THREE from 'three/webgpu';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';
import { hash } from './treeplace.js';
import { SHARED_INSTANCES } from './grass.js';
import { skipWhenEmpty } from './lean.js';

const STEP = 2.5, REACH = 12;   // (m: a spot every so often; trees this near make it woods)
const smooth = (a, b, x) => { const t = Math.min(1, Math.max(0, (x - a) / (b - a))); return t * t * (3 - 2 * t); };
// Soft patches about `s` metres across, 0..1
function patch(x, z, s) {
  const u = x / s, v = z / s, i = Math.floor(u), j = Math.floor(v), a = smooth(0, 1, u - i), b = smooth(0, 1, v - j);
  const h = (p, q) => hash(p, q, 61.3);
  return (h(i, j) * (1 - a) + h(i + 1, j) * a) * (1 - b) + (h(i, j + 1) * (1 - a) + h(i + 1, j + 1) * a) * b;
}

// Where they stand: [{ x, z, y, w, h, kind 0..1, rot, shade, light }] (course metres).
// allowed(x, z): rough, clear of mown grass, sand, paths, roads and buildings
// place: how many and how big where the course is (look.js)
export function placeBushes(trees, heightAt, allowed, amount = 1, place = { bushes: 1, size: 1 }) {
  const cells = new Map(), key = (i, j) => i * 73856093 ^ j * 19349663;
  for (const t of trees) {
    const k = key(Math.floor(t.x / REACH), Math.floor(t.z / REACH));
    if (!cells.has(k)) cells.set(k, []);
    cells.get(k).push(t);
  }
  // (only the ground near a tree is looked at)
  const spots = new Set(), out = [];
  for (const t of trees) {
    const r = Math.max(4, 0.2 * t.h) + 2, a = Math.ceil(r / STEP), ci = Math.floor(t.x / STEP), cj = Math.floor(t.z / STEP);
    for (let i = ci - a; i <= ci + a; i++) for (let j = cj - a; j <= cj + a; j++) spots.add(i * 65536 + j);
  }
  for (const s of spots) {
    const i = Math.round(s / 65536), j = s - i * 65536;
    const x = (i + 0.5 + (hash(i, j, 47) - 0.5) * 0.9) * STEP, z = (j + 0.5 + (hash(i, j, 53) - 0.5) * 0.9) * STEP;
    const keep = 0.8 * amount * place.bushes * (0.25 + 0.75 * smooth(0.2, 0.45, patch(x, z, 16)));
    const pick = hash(i, j, 59);
    if (pick >= keep) continue;
    let count = 0, near = 0;
    const gi = Math.floor(x / REACH), gj = Math.floor(z / REACH);
    for (let a = -1; a <= 1; a++) for (let b = -1; b <= 1; b++) for (const t of cells.get(key(gi + a, gj + b)) || []) {
      const d = Math.hypot(t.x - x, t.z - z);
      if (d <= REACH) count++;
      near = Math.max(near, Math.min(1, (Math.max(4, 0.2 * t.h) + 2 - d) / 2));
    }
    if (pick >= keep * smooth(0.5, 0.9, smooth(1.5, 4, count) * near) || !allowed(x, z)) continue;
    const y = heightAt(x, z);
    if (y === null || y === undefined) continue;
    const tall = hash(i, j, 31) >= 0.5, h = (tall ? 3 + 2.6 * hash(i, j, 41) : 1.5 + 1.4 * hash(i, j, 41)) * place.size;
    out.push({ x, z, y, h, w: h * (tall ? 0.95 : 1.3) * (0.85 + 0.35 * hash(i, j, 43)), kind: hash(i, j, 37), rot: hash(i, j, 67) * 6.283, shade: hash(i, j, 71), light: hash(i, j, 73) });
  }
  return out;
}

// The leaves on each card: small twigs from a tree's leaf picture (four to a picture), scattered every
// way in a rough round patch, some in shade - so no two cards line up, and none shows its corners
export function bushLeaves(tex, seed) {
  const S = 1024, c = document.createElement('canvas'), ctx = c.getContext('2d'), img = tex.image, half = img.width / 2;
  c.width = c.height = S;
  for (let i = 0; i < 130; i++) {
    const h = (k) => hash(seed + i, k, 5.9), a = h(1) * 6.283, d = Math.sqrt(h(2)) * S * 0.41, w = S * (0.075 + 0.05 * h(3));
    ctx.setTransform(1, 0, 0, 1, S / 2 + Math.cos(a) * d, S / 2 + Math.sin(a) * d);
    ctx.rotate(a + Math.PI / 2 + (h(4) - 0.5) * 2.4);
    ctx.filter = `brightness(${(0.4 + 0.75 * (i / 130) + 0.5 * h(5) ** 2).toFixed(2)})`;
    ctx.drawImage(img, h(6) < 0.5 ? 0 : half, h(7) < 0.5 ? 0 : half, half, half, -w / 2, -w / 2, w, w);
  }
  const t = new THREE.CanvasTexture(c);
  t.colorSpace = THREE.SRGBColorSpace; t.premultiplyAlpha = true; t.anisotropy = 4;
  return t;
}

// A bush 1 across and 1 tall, foot at 0: twigs over a few round lobes, dark towards its heart and
// its foot. cards: how many cards of them
function bushGeometry(seed, cards, size) {
  const r = (i, k) => hash(seed + i * 1.7, k, 3.3), parts = [], ao = [], o = new THREE.Object3D(), n = new THREE.Vector3(), c = new THREE.Vector3();
  const lobes = [[0, 0.5, 0, 0.36]];
  for (let i = 0; i < 6; i++) {
    const a = (i / 6) * 6.283 + r(i, 1), up = i % 2 ? 0.26 + 0.12 * r(i, 2) : 0.5 + 0.22 * r(i, 2), d = i % 2 ? 0.27 : 0.17;
    lobes.push([Math.cos(a) * d, up, Math.sin(a) * d, 0.18 + 0.08 * r(i, 3)]);
  }
  for (let i = 0; i < cards; i++) {
    const [lx, ly, lz, lr] = lobes[i % lobes.length];
    // (round the lobe evenly, few of them underneath)
    const el = Math.asin(-0.55 + 1.55 * r(i, 5)), az = r(i, 6) * 6.283, deep = 0.72 + 0.28 * r(i, 7);
    n.set(Math.cos(el) * Math.cos(az), Math.sin(el), Math.cos(el) * Math.sin(az));
    c.set(lx, ly, lz).addScaledVector(n, lr * deep);
    c.y = Math.max(size * 0.5, c.y);
    const g = new THREE.PlaneGeometry(size * (0.8 + 0.4 * r(i, 8)), size * (0.8 + 0.4 * r(i, 8)));
    o.position.copy(c);
    o.lookAt(c.x + n.x, c.y + n.y + 0.25, c.z + n.z);
    o.rotateX((r(i, 9) - 0.5) * 1.9); o.rotateY((r(i, 10) - 0.5) * 1.9); o.rotateZ((r(i, 11) - 0.5) * 1.6);
    o.updateMatrix();
    g.applyMatrix4(o.matrix);
    // (lit as part of its lobe and of the bush, a little as itself: twigs catch the sun apart)
    const whole = new THREE.Vector3(c.x, (c.y - 0.35) * 0.9, c.z).normalize().multiplyScalar(0.6).add(n).normalize();
    const p = g.attributes.position, nn = g.attributes.normal, own = new THREE.Vector3();
    const out = Math.min(1, Math.hypot(c.x / 0.45, (c.y - 0.45) / 0.5, c.z / 0.45));
    for (let k = 0; k < 4; k++) {
      own.fromBufferAttribute(nn, k); if (own.dot(whole) < 0) own.negate();
      own.lerp(whole, 0.6).normalize(); nn.setXYZ(k, own.x, own.y, own.z);
      ao.push((0.12 + 0.88 * smooth(0.5, 1, out)) * (0.2 + 0.8 * smooth(0, 0.65, p.getY(k))) * (0.6 + 0.8 * r(i, 14)));
    }
    parts.push(g);
  }
  const g = mergeGeometries(parts);
  g.setAttribute('leafAo', new THREE.Float32BufferAttribute(ao, 1));
  return g;
}

// How each distance draws them: out to `to` metres, twigs per bush and their size
const LODS = [{ to: 50, cards: 150, size: 0.28, shadow: true }, { to: 150, cards: 72, size: 0.36 }, { to: 350, cards: 24, size: 0.52 }, { to: 900, cards: 9, size: 0.8 }];
// Shades (times the leaves' colour): fresh green, yellower, darker, bluer
const SHADES = [[1, 1, 1], [1.18, 1.04, 0.8], [0.72, 0.76, 0.75], [0.86, 0.96, 1.0]];

export class Bushes {
  // mats: the leaves' materials, one a kind of bush
  constructor(list, mats) {
    this.group = new THREE.Group();
    this.list = list;
    this.count = list.length;
    const m = new THREE.Matrix4(), q = new THREE.Quaternion(), s = new THREE.Vector3(), up = new THREE.Vector3(0, 1, 0), at = new THREE.Vector3();
    this.mats = new Float32Array(list.length * 16); this.cols = new Float32Array(list.length * 3);
    list.forEach((b, i) => {
      b.k = Math.floor(b.kind * mats.length) % mats.length;
      m.compose(at.set(-b.x, b.y - 0.1, b.z), q.setFromAxisAngle(up, b.rot), s.set(b.w, b.h, b.w)).toArray(this.mats, i * 16);
      const c = SHADES[b.shade < 0.45 ? 0 : b.shade < 0.7 ? 1 : b.shade < 0.88 ? 2 : 3], v = 0.85 + 0.3 * b.light;
      this.cols.set([c[0] * v, c[1] * v, c[2] * v], i * 3);
    });
    const per = mats.map((_, k) => list.reduce((n, b) => n + (b.k === k), 0));
    this.lods = LODS.map((L) => mats.map((mat, k) => {
      const room = Math.max(SHARED_INSTANCES, per[k]);
      const mesh = new THREE.InstancedMesh(bushGeometry(11 + k * 7, L.cards, L.size), mat, room);
      mesh.instanceColor = new THREE.InstancedBufferAttribute(new Float32Array(room * 3), 3);
      mesh.count = 0; mesh.castShadow = !!L.shadow; mesh.receiveShadow = true; mesh.frustumCulled = false;
      mesh.layers.set(1); // (not drawn into the pond reflections)
      skipWhenEmpty(mesh);
      this.group.add(mesh);
      return mesh;
    }));
    this.last = null;
  }

  // Which are drawn, and how finely: again whenever the camera has moved or turned a little
  update(camera) {
    const p = camera.position, d = camera.getWorldDirection(new THREE.Vector3()), l = Math.hypot(d.x, d.z) || 1, now = performance.now();
    if (this.last && ((Math.hypot(p.x - this.last.x, p.z - this.last.z) < 6 && d.dot(this.last.d) > 0.985) || now - this.last.t < 150)) return;
    this.last = { x: p.x, z: p.z, d, t: now };
    for (const L of this.lods) for (const mesh of L) mesh.count = 0;
    for (let i = 0; i < this.list.length; i++) {
      const b = this.list[i], dx = -b.x - p.x, dz = b.z - p.z, r = Math.hypot(dx, dz);
      if (r > LODS[3].to || (r > 25 && dx * d.x + dz * d.z < 0.1 * r * l)) continue; // (far off, or behind)
      const mesh = this.lods[LODS.findIndex((L) => r <= L.to)][b.k], n = mesh.count++;
      mesh.instanceMatrix.array.set(this.mats.subarray(i * 16, i * 16 + 16), n * 16);
      mesh.instanceColor.array.set(this.cols.subarray(i * 3, i * 3 + 3), n * 3);
    }
    for (const L of this.lods) for (const mesh of L) {
      for (const [a, k] of [[mesh.instanceMatrix, 16], [mesh.instanceColor, 3]]) { a.clearUpdateRanges(); a.addUpdateRange(0, Math.max(1, mesh.count) * k); a.needsUpdate = true; }
    }
  }
}
