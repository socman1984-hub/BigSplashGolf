// A ball going into the water, as the Unreal game has it (OTGSplash there): the water itself moves - a
// hollow opens, fills, throws up a hump, and a swell rolls out from it - with a few small drops thrown
// up. Also the rings of drops falling back and fish rising, and the rain's on the water. Only how it
// looks: the ball's flight has no part in it.
//
// The splash's shape and its numbers are uopengolf's OpenGolfSplash (https://github.com/digitalhand/uopengolf,
// Copyright (c) 2026 uopengolf contributors, MIT: see NOTICE.md). In centimetres and seconds up to WaveField.
import * as THREE from 'three/webgpu';
import { Fn, If, vec2, vec3, float, uniform, texture, length, sin, atan, positionLocal, floor, fract, dot, exp, clamp, smoothstep, time, distance, cameraPosition } from 'three/tsl';

const G = 981, DRAG = 0.6, BALL = 2.1335, DAMP = 7;

export function splashShape(mps, angleDeg) {
  const v = Math.max(mps, 0.1), crown = Math.min(48, Math.max(14, Math.floor(14 + v * 0.8))), speed = 25 * v ** 0.75 + 60;
  return {
    crown, speed, lean: 0.1 + 0.3 * Math.cos((Math.min(90, Math.max(0, angleDeg)) * Math.PI) / 180),
    spray: 4 * crown, spraySpeed: 1.15 * speed, jet: Math.min(18, Math.max(6, Math.floor(6 + v * 0.3))), jetSpeed: 100 + 8 * v,
    // (the dip its splash leaves in the water: most shots come down at about 20 m/s, 23 cm)
    hollow: Math.min(2.9 * BALL * (1.5 + 0.55 * Math.sqrt(v)), 25),
    strength: Math.min(4.5, Math.max(0.3, 2 * (Math.max(v, 0.5) / 12) ** 0.6)),
  };
}

// Bessel's J0, by its integral (the average of cos(x sin t) over half a turn), every 0.05 up to 260
const J_STEP = 0.05;
let J0 = null;
function bessel() {
  if (J0) return J0;
  J0 = new Float32Array(260 / J_STEP + 2);
  for (let i = 0; i < J0.length; i++) {
    const x = i * J_STEP;
    if (x > 25) { // (far out, its limit)
      const c = x - Math.PI / 4;
      J0[i] = Math.sqrt(2 / (Math.PI * x)) * (Math.cos(c) + Math.sin(c) / (8 * x));
      continue;
    }
    let s = 0;
    for (let k = 0; k < 48; k++) s += Math.cos(x * Math.sin(((k + 0.5) / 48) * Math.PI));
    J0[i] = s / 48;
  }
  return J0;
}

// The water's height (cm) T seconds after a hollow R cm in radius opened in it, at out.length places from
// its middle to far cm, exactly as small waves on deep water go: the hollow is a sum of rings of every
// wavelength, and each rises and falls at its own rate, the long ones slower and travelling faster
export function waveAt(t, R, far, out) {
  out.fill(0);
  if (t <= 0) return out;
  const J = bessel(), WAVES = 56, dk = 7 / R / WAVES, n = out.length, e = Math.min(1, t / 0.07), deep = 0.6 * R * e * e * (3 - 2 * e);
  for (let w = 0; w < WAVES; w++) {
    const k = (w + 0.5) * dk;
    const a = -deep * ((k * k * R ** 4) / 8) * Math.exp((-k * k * R * R) / 4) * Math.cos(Math.sqrt(G * k) * t) * Math.exp(-DAMP * k * k * t) * k * dk;
    if (Math.abs(a) < 1e-6) continue;
    const step = (k * far) / (n - 1) / J_STEP;
    for (let i = 0, x = 0; i < n; i++, x += step) {
      const q = x | 0;
      if (q + 1 >= J.length) break;
      out[i] += a * (J[q] + (J[q + 1] - J[q]) * (x - q));
    }
  }
  return out;
}

// ---- the moving water, for the shaders: up to SLOTS places at once, each a row of a small picture (height
// and slope from the middle out), worked out afresh each frame
const SLOTS = 10, W = 96;
class WaveField {
  constructor() {
    this.data = new Uint16Array(W * SLOTS * 4);
    this.tex = new THREE.DataTexture(this.data, W, SLOTS, THREE.RGBAFormat, THREE.HalfFloatType);
    this.tex.minFilter = this.tex.magFilter = THREE.LinearFilter; this.tex.needsUpdate = true;
    this.at = Array.from({ length: SLOTS }, () => uniform(new THREE.Vector4(0, 0, 0, 0))); // (scene x, z, reach in m, turn)
    this.items = new Array(SLOTS).fill(null);
    this.any = uniform(0);
    this.row = new Float32Array(W);
  }

  // At scene (x, z): a hollow R cm across; big ones keep the first two rows
  add(x, z, R, life, big = false) {
    const lo = big ? 0 : 2, hi = big ? 2 : SLOTS;
    let best = lo;
    for (let i = lo; i < hi; i++) { const a = this.items[i], b = this.items[best]; if (!a) { best = i; break; } if (a.age / a.life > (b ? b.age / b.life : 2)) best = i; }
    this.items[best] = { x, z, R, life, age: 0, turn: Math.random() * 6.28 };
    return best;
  }

  update(dt) {
    let on = 0;
    this.items.forEach((w, i) => {
      const u = this.at[i].value;
      if (!w) return;
      w.age += dt;
      if (w.age >= w.life) { this.items[i] = null; u.z = 0; return; }
      const far = 3 * w.R + 110 * w.age, H = waveAt(w.age, w.R, far, this.row), left = Math.min(1, (w.life - w.age) / (0.45 * w.life));
      const half = THREE.DataUtils.toHalfFloat, dr = far / (W - 1);
      for (let k = 0; k < W; k++) H[k] *= left * Math.min(1, (W - 1 - k) / 11);
      for (let k = 0; k < W; k++) {
        const o = (i * W + k) * 4;
        this.data[o] = half(H[k] / 100);
        this.data[o + 1] = half(k ? (H[Math.min(k + 1, W - 1)] - H[k - 1]) / (2 * dr) : 0);
      }
      u.set(w.x, w.z, far / 100, w.turn);
      on = 1;
    });
    if (on) this.tex.needsUpdate = true;
    this.any.value = on;
  }
}
export const waves = new WaveField();

const rowAt = (i, u) => texture(waves.tex, vec2(u.mul((W - 1) / W).add(0.5 / W), (i + 0.5) / SLOTS)).level(0);

// The slope of the moving water at a scene (x, z) (vec2, metres per metre)
export const waveSlope = Fn(([p]) => {
  const s = vec2(0, 0).toVar();
  If(waves.any.greaterThan(0), () => {
    waves.at.forEach((c, i) => {
      const q = p.sub(c.xy), d = length(q).add(1e-4);
      If(d.lessThan(c.z), () => {
        // (a little out of round and uneven, as real ones are)
        const a = atan(q.y, q.x), out = d.mul(sin(a.mul(3).add(c.w)).mul(0.03).add(sin(a.mul(7).sub(c.w.mul(2))).mul(0.018)).add(1)).div(c.z).min(1);
        const even = sin(a.mul(2).add(c.w.mul(3))).mul(0.16).add(sin(a.mul(5).sub(c.w)).mul(0.12)).add(sin(a.mul(13).add(c.w.mul(5))).mul(0.1)).add(1);
        s.addAssign(q.div(d).mul(rowAt(i, out).y).mul(even));
      });
    });
  });
  return s;
});

// The rain's rings: in each square of two grids, one drop at a time, each somewhere else, its ring growing
// to a hand's width. Fades out by 26 m, where a ring is too small to make out
export const rainFall = uniform(0); // (0 dry .. 1 heavy)
export const rainSlope = Fn(([p]) => {
  const s = vec2(0, 0).toVar(), near = smoothstep(26, 12, distance(cameraPosition.xz, p)).mul(rainFall);
  If(near.greaterThan(0.001), () => {
    for (const [size, shift, rate] of [[0.42, 0, 1.15], [0.55, 19.7, 0.9]]) {
      const g = p.div(size).add(shift), cell = floor(g);
      const h = (k) => fract(sin(dot(cell, vec2(127.1 + k, 311.7 - k * 2.3))).mul(43758.5453));
      const t = time.mul(rate).add(h(0)), n = floor(t), age = fract(t);
      const r = (k) => fract(sin(dot(cell.add(n.mul(1.7)), vec2(269.5 + k, 183.3 + k * 3.1))).mul(43758.5453));
      const q = g.sub(cell).sub(vec2(r(0), r(1)).mul(0.4).add(0.3)).mul(size), d = length(q).add(1e-4);
      const off = d.sub(age.mul(0.13).add(0.01)), wide = float(0.018);
      const there = clamp(rainFall.mul(1.3).sub(r(2)).mul(8), 0, 1);
      s.addAssign(q.div(d).mul(sin(off.mul(Math.PI).div(wide))).mul(exp(off.mul(off).div(wide.mul(wide)).negate())).mul(age.oneMinus().mul(age.oneMinus())).mul(there).mul(0.5));
    }
  });
  return s.mul(near);
});

// The sheet of water that moves: a disc over the pond, drawn with the pond's own water, its points lifted
// by the wave of the row it stands for (see waterMaterial's lift)
export const sheetReach = uniform(1), sheetRow = uniform(0);
export const sheetLift = () => {
  const d = length(positionLocal.xz).min(1);
  const h = texture(waves.tex, vec2(d.mul((W - 1) / W).add(0.5 / W), sheetRow.add(0.5).div(SLOTS))).level(0).x;
  return vec3(positionLocal.x.mul(sheetReach), h, positionLocal.z.mul(sheetReach));
};
function sheetGeometry() {
  const RINGS = 72, SEG = 96, pos = [0, 0, 0], idx = [];
  for (let k = 1; k <= RINGS; k++) for (let s = 0; s < SEG; s++) { const a = (s / SEG) * Math.PI * 2, r = k / RINGS; pos.push(Math.cos(a) * r, 0, Math.sin(a) * r); }
  const at = (k, s) => 1 + (k - 1) * SEG + (s % SEG);
  for (let s = 0; s < SEG; s++) idx.push(0, at(1, s + 1), at(1, s));
  for (let k = 1; k < RINGS; k++) for (let s = 0; s < SEG; s++) idx.push(at(k, s), at(k, s + 1), at(k + 1, s), at(k + 1, s), at(k, s + 1), at(k + 1, s + 1));
  const g = new THREE.BufferGeometry(), n = new Float32Array(pos.length);
  for (let i = 1; i < n.length; i += 3) n[i] = 1;
  g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3)); g.setAttribute('normal', new THREE.BufferAttribute(n, 3)); g.setIndex(idx);
  return g;
}

const UP = new THREE.Vector3(0, 1, 0);
export class WaterSplash {
  constructor() {
    this.group = new THREE.Group();
    const mesh = (max, mat, detail) => {
      const m = new THREE.InstancedMesh(new THREE.IcosahedronGeometry(1, detail), mat, max);
      m.count = 0; m.frustumCulled = false; m.renderOrder = 7; m.layers.set(1); this.group.add(m);
      return m;
    };
    this.drops = mesh(140, new THREE.MeshStandardNodeMaterial({ color: 0xb4bfc0, roughness: 0.06, transparent: true, opacity: 0.7, depthWrite: false }), 2);
    this.spray = mesh(400, new THREE.MeshStandardNodeMaterial({ color: 0xe8eef0, roughness: 1, transparent: true, opacity: 0.4, depthWrite: false }), 0);
    this.sheet = null; this.items = []; this.slot = -1;
    this._m = new THREE.Matrix4(); this._q = new THREE.Quaternion(); this._s = new THREE.Vector3(); this._p = new THREE.Vector3();
  }

  // The sheet's material, the pond's own with the lift (null: none here - a stream, or no WebGPU)
  setSheet(mat) {
    if (!this.sheet) {
      this.sheet = new THREE.Mesh(sheetGeometry(), mat);
      this.sheet.frustumCulled = false; this.sheet.layers.set(1); this.sheet.renderOrder = 0.5; this.sheet.visible = false;
      this.group.add(this.sheet);
    }
    if (mat) this.sheet.material = mat;
  }

  // At scene (x, y, z), y the water's surface; dir: the way the ball was going (scene x, z)
  add(x, y, z, { mps = 20, angle = 45, dir = [0, 0], lift = true } = {}) {
    const S = splashShape(mps, angle);
    this.slot = waves.add(x, z, S.hollow, 2.4 + 0.5 * S.strength, true);
    this.at = lift && this.sheet ? { x, y, z } : null;
    if (mps < 1.5) return;
    const throwUp = (el, sp, r, delay, fine) => {
      const a = Math.random() * 6.283, e = (el * Math.PI) / 180, h = Math.cos(e) * sp, lean = S.lean * sp * 0.5;
      this.items.push({ x, y, z, vx: (Math.cos(a) * h + dir[0] * lean) / 100, vy: (Math.sin(e) * sp) / 100, vz: (Math.sin(a) * h + dir[1] * lean) / 100, r: r / 100, delay, fine, level: y });
    };
    const rnd = (a, b) => a + Math.random() * (b - a);
    for (let i = 0; i < S.crown; i++) throwUp(rnd(55, 80), S.speed * rnd(0.6, 1), rnd(0.25, 0.95), 0, false);
    for (let i = 0; i < S.jet; i++) throwUp(rnd(87, 90), S.jetSpeed * rnd(0.45, 1), rnd(0.35, 1.1), 0.12, false);
    for (let i = 0; i < S.spray; i++) throwUp(rnd(55, 80), S.spraySpeed * rnd(0.5, 1), rnd(0.12, 0.35), 0, true);
  }

  update(dt) {
    dt = Math.min(dt, 0.05);
    waves.update(dt);
    if (this.sheet) {
      const w = this.at && waves.items[this.slot];
      this.sheet.visible = !!w;
      if (w) { this.sheet.position.set(this.at.x, this.at.y, this.at.z); sheetReach.value = waves.at[this.slot].value.z; sheetRow.value = this.slot; }
    }
    if (!this.items.length && !this.drops.count && !this.spray.count) return;
    let n = 0, f = 0;
    this.items = this.items.filter((d) => {
      if (d.delay > 0) { d.delay -= dt; return true; }
      const k = Math.exp(-DRAG * dt);
      d.vx *= k; d.vz *= k; d.vy = d.vy * k - 9.81 * dt;
      d.x += d.vx * dt; d.y += d.vy * dt; d.z += d.vz * dt;
      if (d.y < d.level && d.vy < 0) {
        // (the bigger drops each leave a small ring where they come down)
        if (!d.fine && d.r > 0.005 && Math.random() < 0.3) waves.add(d.x, d.z, 3 + 300 * d.r, 1.1);
        return false;
      }
      const sp = Math.hypot(d.vx, d.vy, d.vz), long = 1 + sp * (d.fine ? 0.9 : 0.25), m = d.fine ? this.spray : this.drops;
      this._q.setFromUnitVectors(UP, this._p.set(d.vx / sp, d.vy / sp, d.vz / sp));
      this._m.compose(this._p.set(d.x, d.y, d.z), this._q, this._s.set(d.r, d.r * long, d.r));
      const at = d.fine ? f : n;
      if (at < m.instanceMatrix.count) { m.setMatrixAt(at, this._m); if (d.fine) f++; else n++; }
      return true;
    });
    this.drops.count = n; this.spray.count = f;
    this.drops.instanceMatrix.needsUpdate = this.spray.instanceMatrix.needsUpdate = true;
  }

  dispose() { for (const m of [this.drops, this.spray, this.sheet]) if (m) { m.geometry.dispose(); if (m !== this.sheet) m.material.dispose(); } }
}
