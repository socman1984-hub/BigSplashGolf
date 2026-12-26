// Keeping the work for each frame down: the time goes on preparing every draw, not on the picture
// itself (at a quarter of the pixels a frame takes just as long). None of this changes what's seen.

import * as THREE from 'three/webgpu';

const KEEP = 180; // (every how many frames an empty mesh is drawn anyway)
let turn = 0;

// Which views (the player's, the pond mirror's, the sun's shadows) draw a mesh with nothing in it.
// An instanced mesh that has no copies in reach just now still costs a whole draw, in each view, and
// the woods have hundreds. Hiding it isn't enough: the first time a mesh is drawn it's set up, which
// stalls the picture if it happens as you play. So each view draws it a few times first, then only
// now and again, which also keeps it ready when the light or the water changes.
class LeanLayers extends THREE.Layers {
  constructor(mesh) {
    super();
    this.mask = mesh.layers.mask;
    this.mesh = mesh; this.views = new WeakMap(); this.at = turn++ % KEEP;
  }
  test(view) {
    if (!super.test(view)) return false;
    const n = (this.views.get(view) || 0) + 1;
    this.views.set(view, n);
    return this.mesh.count > 0 || n <= 3 || n % KEEP === this.at;
  }
}
export function skipWhenEmpty(mesh) { mesh.layers = new LeanLayers(mesh); }

// The sun's shadows are all drawn with one material, which takes on each thing's own cut-out setting
// in turn. Every change between solid (bark) and cut out (leaves) counts as a new version of it, and
// then everything drawn after works out its key again, every frame. What each thing's own setting is
// never changes, so here it's a plain value. (Called before each view is drawn.)
export function steadyShadows(scene) {
  const m = scene.overrideMaterial;
  if (!m?.isShadowPassMaterial || Object.hasOwn(m, 'alphaTest')) return;
  Object.defineProperty(m, 'alphaTest', { value: m.alphaTest, writable: true, enumerable: true, configurable: true });
}
