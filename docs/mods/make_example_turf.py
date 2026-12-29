"""Makes the example turf mod: patches of grass blades for the mown grass (docs/modding.md, Change the mown grass).

    python make_example_turf.py            the example, as example-turf.zip beside this file
    python make_example_turf.py My folder  the same as a mod's folder, to try your own numbers in

Change the numbers in CUTS, run it again and start a round. It needs only Python 3, nothing to install.
"""
import json, math, random, struct, sys, zipfile
from pathlib import Path

# patch: a side of the square, cm. height: a blade's shortest and tallest, cm. width: mm. lean: how far its
# tip leans over, as a share of its height. steps: how many pieces a blade bends in (more: smoother, slower).
# tip: how wide its end is, as a share of its foot (0: a point, as grass that hasn't been cut lately)
CUTS = {
    "green":     dict(patch=20, blades=520, height=(0.40, 0.55), width=(0.9, 1.3), lean=0.20, steps=2, tip=0.7),
    "fringe":    dict(patch=20, blades=480, height=(0.75, 1.00), width=(1.2, 1.7), lean=0.25, steps=2, tip=0.7),
    "fairway":   dict(patch=20, blades=460, height=(0.95, 1.35), width=(1.4, 2.0), lean=0.30, steps=2, tip=0.6),
    "first_cut": dict(patch=20, blades=260, height=(2.00, 3.00), width=(1.1, 1.7), lean=0.35, steps=3, tip=0.4),
    "rough":     dict(patch=30, blades=250, height=(6.00, 11.0), width=(1.6, 2.6), lean=0.55, steps=5, tip=0.0),
}
MOD = {"name": "Example turf", "author": "Big Splash Golf", "about": "Blades for all the mown grass, to copy and change."}
README = """Example turf: a mod for Big Splash Golf
=======================================

It replaces the blades of grass on the greens, fringes, fairways, tees, first cut and rough.

To use it: unzip it into Documents\\Big Splash Golf\\Mods, so there is a folder there called Example turf, and
start a round. Its tick box in Add-ons > Mods turns it off.

To make your own: copy the folder, give it a new name, and change "name" and "author" in mod.json. Then
  - open a file from the turf folder in Blender (File > Import > glTF 2.0), change the blades, and export
    it over the old one (File > Export > glTF 2.0, format glTF Binary, compression off), or
  - change the numbers in make_example_turf.py, which made these files.
Delete the files for any grass you want left as the game has it.

The game colors the blades to match the grass they stand on, so the green in these files is only for
looking at them in Blender.

Copy it, change it and share it as you like.
The guide: https://github.com/socman1984-hub/BigSplashGolf/blob/main/docs/modding.md
"""


def patch(name, patch, blades, height, width, lean, steps, tip):
    """The patch's points, normals and triangles, in metres, y up, its middle at 0"""
    r = random.Random(name)
    side, n = patch / 100, math.ceil(math.sqrt(blades))
    spots = r.sample(range(n * n), blades)   # (one blade to a square of a grid, anywhere in it: even, but in no rows)
    P, N, I = [], [], []
    for s in spots:
        x = ((s % n + r.random()) / n - 0.5) * side
        z = ((s // n + r.random()) / n - 0.5) * side
        h, w = r.uniform(*height) / 100, r.uniform(*width) / 1000
        over, face = r.uniform(0, math.tau), r.uniform(0, math.tau)
        far = h * lean * r.uniform(0.3, 1)
        ox, oz, fx, fz = math.cos(over), math.sin(over), math.cos(face), math.sin(face)
        base, rows = len(P), []
        for i in range(steps + 1):
            t = i / steps
            cx, cy, cz = x + ox * far * t * t, h * t, z + oz * far * t * t
            # (a pointed blade keeps its width most of the way up)
            half = w / 2 * (1 - (1 - tip) * (t if tip else t ** 3))
            # (square to the blade's face and to the way it runs here)
            up = (ox * far * 2 * t, h, oz * far * 2 * t)
            nx, ny, nz = up[1] * fz, up[2] * fx - up[0] * fz, -up[1] * fx
            k = math.sqrt(nx * nx + ny * ny + nz * nz)
            row = []
            for e in ((-half, half) if half > 1e-6 else (0,)):
                row.append(len(P))
                P.append((cx + fx * e, cy, cz + fz * e))
                N.append((nx / k, ny / k, nz / k))
            rows.append(row)
        for a, b in zip(rows, rows[1:]):
            I += [a[0], a[1], b[0]] if len(b) == 1 else [a[0], a[1], b[1], a[0], b[1], b[0]]
    return P, N, I


def glb(name, P, N, I):
    data = b"".join(struct.pack("<3f", *v) for v in P + N) + struct.pack("<%dI" % len(I), *I)
    n = len(P) * 12
    doc = {
        "asset": {"version": "2.0", "generator": "Big Splash Golf example turf"},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": name}],
        "meshes": [{"name": name, "primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1}, "indices": 2, "material": 0}]}],
        "materials": [{"name": "Grass", "doubleSided": True, "pbrMetallicRoughness": {"baseColorFactor": [0.12, 0.25, 0.05, 1], "metallicFactor": 0, "roughnessFactor": 0.8}}],
        "buffers": [{"byteLength": len(data)}],
        "bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": n, "target": 34962}, {"buffer": 0, "byteOffset": n, "byteLength": n, "target": 34962},
                        {"buffer": 0, "byteOffset": 2 * n, "byteLength": len(I) * 4, "target": 34963}],
        "accessors": [{"bufferView": 0, "componentType": 5126, "count": len(P), "type": "VEC3",
                       "min": [struct.unpack("<f", struct.pack("<f", min(v[a] for v in P)))[0] for a in range(3)],
                       "max": [struct.unpack("<f", struct.pack("<f", max(v[a] for v in P)))[0] for a in range(3)]},
                      {"bufferView": 1, "componentType": 5126, "count": len(N), "type": "VEC3"},
                      {"bufferView": 2, "componentType": 5125, "count": len(I), "type": "SCALAR"}],
    }
    head = json.dumps(doc, separators=(",", ":")).encode()
    head += b" " * (-len(head) % 4)
    return (struct.pack("<4sII", b"glTF", 2, 28 + len(head) + len(data)) + struct.pack("<I4s", len(head), b"JSON") + head
            + struct.pack("<I4s", len(data), b"BIN\0") + data)


def files():
    yield "mod.json", (json.dumps(MOD, indent=2) + "\n").encode()
    yield "README.txt", README.replace("\n", "\r\n").encode()
    for name, cut in CUTS.items():
        P, N, I = patch(name, **cut)
        print(f"{name}: {cut['blades']} blades, {len(I) // 3} triangles")
        yield f"turf/{name}.glb", glb(name, P, N, I)


if __name__ == "__main__":
    if len(sys.argv) > 1:
        out = Path(" ".join(sys.argv[1:]))
        for name, data in files():
            (out / name).parent.mkdir(parents=True, exist_ok=True)
            (out / name).write_bytes(data)
    else:
        out = Path(__file__).with_name("example-turf.zip")
        with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
            for name, data in files():
                z.writestr(zipfile.ZipInfo("Example turf/" + name, (2026, 1, 1, 0, 0, 0)), data, zipfile.ZIP_DEFLATED)
    print("Made", out)
