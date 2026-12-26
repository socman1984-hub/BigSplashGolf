// The newer look, brought over from the Unreal game: its GolfTurf surfaces, its warm olive turf,
// mottled rough, straw in the deep rough, and the air's haze. Only how things are drawn: nothing
// here moves a tree, a blade's place or an outline, so what the Unreal game is given (the export,
// export-unreal.js) stays as it was. Off with ?oldlook, and always off in the helper's hidden export.
// The numbers were set by photographing the same spots in both games (Majestic Springs, midday, calm).

import * as THREE from 'three/webgpu';
import { uniform, vec2, vec3, floor, fract, mix, dot, clamp, smoothstep, texture } from 'three/tsl';

const params = new URLSearchParams(globalThis.location?.search || '');
export const look = { on: !params.has('oldlook') && !params.has('export') };

const rgb = (r, g, b) => uniform(new THREE.Vector3(r, g, b));
// Each surface's colour (linear, before the light)
export const turf = {
  fairway: rgb(0.151, 0.185, 0.042), fringe: rgb(0.142, 0.173, 0.039), green: rgb(0.212, 0.225, 0.053),
  rough: rgb(0.105, 0.15, 0.018), blade: rgb(0.232, 0.325, 0.115), native: rgb(0.07, 0.098, 0.018),
  sand: rgb(0.614, 0.439, 0.222), leaf: rgb(1.95, 1.65, 1.25),
  olive: rgb(1.12, 1, 0.42), even: uniform(0.6), shade: uniform(2.4), crown: uniform(1.38), bough: uniform(5), gap: uniform(0.15),
  // (far woods, trees.js farSpots: spot size for each metre away, how strong, and how much lighter)
  spot: uniform(0.0014), spark: uniform(1), farLeaf: rgb(3.5, 3, 2.5), farBush: rgb(3.4, 3.7, 2.8), bush: rgb(2.3, 1.9, 1),
  // (grass with the sun behind you is lit blade by blade with no shade showing, so it's brighter)
  sunny: uniform(0.6), cloudy: uniform(0),
  pond: rgb(0.03, 0.105, 0.22), mirror: rgb(0.6, 0.78, 1),
  mow: uniform(0.09), vary: uniform(1),
};
// The light (scene.js updateLighting): how it differs from the older look's
export const light = { sun: 1.3, sunColour: [1, 0.93, 0.8], sky: 1.15, skyColour: 0xe6ecf2, cloudy: [1, 0.8, 0.7], ground: 0x6b6a3e, exposure: 1, fog: 0x7fb2dc, air: 0.42 };
// Haze in the air near the course: how much of it there can be (0 none), and how quickly it gathers (m)
export const air = { amount: uniform(0), reach: uniform(500) };

// ---- where the course is: the numbers above were matched on parkland in Ohio, and the turf's hold
// anywhere, but dry country has clear air, straw in its rough and no wildflowers, and mountain woods
// have cool greens and low scrub. air: how much haze; olive, leaf, far, bush: the leaves' colours (as
// above); bushes: how many, and their size; straw: the least of it in the tall grass (0..1),
// and its colour
const HOME = { air: 1, olive: turf.olive.value.toArray(), leaf: turf.leaf.value.toArray(), far: turf.farLeaf.value.toArray(), farBush: turf.farBush.value.toArray(), bush: turf.bush.value.toArray(), bushes: 1, size: 1, straw: 0, gold: [0.56, 0.43, 0.07], flowers: true };
const COOL = { olive: [1, 1.02, 0.55], leaf: [1.6, 1.62, 1.25], far: [2.7, 2.75, 2.2] };
const DRY = { ...COOL, air: 0.45, bush: [1.5, 1.5, 0.95], farBush: [2.4, 2.6, 2], bushes: 0.5, size: 0.6, straw: 0.75, gold: [0.43, 0.36, 0.15], flowers: false };
const PLACES = {
  mountain: { ...COOL, air: 0.6, bush: [1.15, 1.25, 0.85], farBush: [2, 2.3, 1.8], bushes: 0.45, size: 0.55 },
  pacificnw: { ...COOL, bush: [1.5, 1.6, 0.95] },
  desert: DRY, sonoran: DRY, socal: { ...DRY, air: 0.7 }, calcoast: { ...DRY, air: 0.9, straw: 0.5 },
  mediterranean: { ...DRY, air: 0.8, straw: 0.5, flowers: true },
};
export const place = { ...HOME };
export function setPlace(region) {
  Object.assign(place, HOME, PLACES[region]);
  for (const [k, u] of [['olive', turf.olive], ['leaf', turf.leaf], ['far', turf.farLeaf], ['farBush', turf.farBush], ['bush', turf.bush]]) u.value.fromArray(place[k]);
}

// ---- the GolfTurf ground pictures (made by the Big Splash Golf authors), each surface a layer of one
// array picture: a shader may only read 16 pictures, and apart they would be twelve
export const LAYERS = ['fairway', 'fringe', 'green', 'semirough', 'rough', 'sand'];
const MEAN = [[0.0681, 0.1275, 0.0274], [0.0732, 0.1342, 0.0313], [0.0973, 0.1619, 0.0428], [0.0553, 0.0987, 0.0232], [0.047, 0.0744, 0.0205], [0.5258, 0.4029, 0.2533]];
const SIZE = 1024, arrays = {};
function layered(kind, srgb) {
  if (arrays[kind]) return arrays[kind];
  const t = new THREE.DataArrayTexture(new Uint8Array(SIZE * SIZE * 4 * LAYERS.length), SIZE, SIZE, LAYERS.length);
  t.colorSpace = srgb ? THREE.SRGBColorSpace : THREE.NoColorSpace;
  t.wrapS = t.wrapT = THREE.RepeatWrapping;
  t.magFilter = THREE.LinearFilter; t.minFilter = THREE.LinearMipmapLinearFilter;
  t.generateMipmaps = true; t.anisotropy = 8;
  return (arrays[kind] = t);
}
let loading = null;
export function loadTurf() {
  if (!look.on) return Promise.resolve();
  return (loading ||= Promise.all(['color', 'normal'].map(async (kind) => {
    const t = layered(kind, kind === 'color'), c = document.createElement('canvas');
    c.width = c.height = SIZE;
    const ctx = c.getContext('2d', { willReadFrequently: true });
    for (const [i, name] of LAYERS.entries()) {
      const img = new Image();
      img.src = `/textures/gt_${name}_${kind}.jpg`;
      await img.decode();
      ctx.drawImage(img, 0, 0, SIZE, SIZE);
      t.image.data.set(ctx.getImageData(0, 0, SIZE, SIZE).data, i * SIZE * SIZE * 4);
    }
    t.needsUpdate = true;
  })));
}
// A surface's picture over its own average colour (so it adds the blades, not a colour): its 2.5 m
// repeat, and a second, larger one that takes over further off, where the first would show as a grid
const LUMA = vec3(0.2126, 0.7152, 0.0722);
export function turfDetail(name, q, camD) {
  const i = LAYERS.indexOf(name), m = vec3(...MEAN[i]), tex = layered('color', true);
  const read = (scale, off) => {
    const c = texture(tex, q.mul(scale).add(off)).depth(i).rgb;
    return clamp(mix(vec3(dot(c, LUMA).div(dot(m, LUMA))), c.div(m), 0.6), 0.2, 2.6);
  };
  return mix(read(0.4, 0), read(0.148, 0.37), smoothstep(8, 35, camD).mul(0.35).add(0.1));
}
// How much brighter grass is with the sun right behind you: toEye, toSun: directions (scene)
export const sunBehind = (toEye, toSun) => smoothstep(0.84, 1, dot(toEye, toSun)).mul(turf.sunny).add(1);
// Under heavy cloud (turf.cloudy 0..1) dark olive grass turns a strong plain green on screen: greyed
// (the mown turf, lighter, needs less of it: with as much it goes brown)
export const underCloud = mix(vec3(1), vec3(1.18, 0.87, 1.6), turf.cloudy);
export const underCloudMown = mix(vec3(1), vec3(1.05, 0.95, 1.2), turf.cloudy);
export const turfNormal = (name, q) => texture(layered('normal', false), q.mul(0.4)).depth(LAYERS.indexOf(name)).xyz;

// ---- soft patches (value noise; no sin(): the same on every graphics card)
const hash = (p) => { const a = fract(vec3(p.x, p.y, p.x).mul(0.1031)), b = a.add(dot(a, a.yzx.add(33.33))); return fract(b.x.add(b.y).mul(b.z)); };
export function patches(p) {
  const i = floor(p), f = fract(p), u = f.mul(f).mul(f.mul(-2).add(3));
  return mix(mix(hash(i), hash(i.add(vec2(1, 0))), u.x), mix(hash(i.add(vec2(0, 1))), hash(i.add(vec2(1, 1))), u.x), u.y);
}
// The rough's mottling, the Unreal game's (build_course.py ROUGH_PATCH_*): areas a few metres across
// lighter and yellower or darker and bluer, with drier spots. The ground and its blades both read it.
export function roughPatches(q) {
  const a = patches(q.div(7)), b = patches(q.div(1.8).add(31.7)), c = patches(q.div(1.08).add(71.3));
  const d = clamp(a.mul(0.6).add(b.mul(0.4)).sub(0.5).mul(2.5), -1, 1);
  const m = vec3(d.mul(0.07).add(1), 1, d.mul(-0.12).add(1)).mul(d.mul(0.12).add(1));
  return mix(vec3(1), mix(m, m.mul(vec3(1.25, 1.05, 0.6)), smoothstep(0.74, 0.92, c).mul(0.18)), turf.vary);
}
// The mown turf's: fainter, broader, a few of them dry
export function mownPatches(q) {
  const a = patches(q.div(5.5).add(11.3)), b = patches(q.div(1.3).add(57.1)), d = a.mul(0.65).add(b.mul(0.35));
  const m = vec3(d.sub(0.5).mul(0.24).add(1));
  return mix(vec3(1), mix(m, m.mul(vec3(1.16, 1.0, 0.72)), smoothstep(0.58, 0.8, d).mul(0.55)), turf.vary);
}
