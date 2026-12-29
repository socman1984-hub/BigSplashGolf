# Make a mod

A mod is a folder of your own things for the game: pictures that replace the golf ball, the flag, the
grass and the sand, and 3D models of buildings, objects, trees and grass to put on a course. Pictures need
only a paint program; models need a 3D program such as Blender. Nothing in a mod runs as a program.
Mods are in the Unreal version only.

## Start one

1. In the game's main menu, open **Add-ons > Mods** and press **Start a mod of your own**. It makes a
   folder called `My mod` with a ball and a flag in it, and opens it.
2. Paint over `ball.png` or `flag.png` and save.
3. Start a round or the driving range. To see a later change, go back to the menu and start again.

## Use someone else's

Unzip it into `Documents\Big Splash Golf\Mods`, so the mod has a folder of its own there (**Open the mods
folder** on the Mods page goes to it; if you first played before version 0.46.2 it's
`Documents\OpenTeeGolf\Mods`). It's on straight away; its tick box turns it off. If two mods
replace the same thing, the one higher in the list is used. The list is in order of folder name, so
rename a folder to move it up.

## What you can replace

Each picture's name says what it replaces. PNG or JPEG.

| File name | Replaces |
| --- | --- |
| `ball` | the golf ball |
| `flag` | the flag |
| `tee` | the tee boxes |
| `fairway` | the fairways |
| `green` | the greens |
| `fringe` | the fringe around the greens |
| `first_cut` | the first cut, beside the fairways |
| `rough` | the rough |
| `sand` | the bunkers' sand |

- **Ball**: the picture wraps around it like a map of the world, so make it twice as wide as it is
  high (1024 x 512 is plenty). The dimples stay. When several players share a hole, each one's color
  is laid over it so the balls can be told apart.
- **Flag**: 55 wide to 36 high (1100 x 720, say). Lettering reads the right way from both sides, so
  the pole is at the picture's left from one side and its right from the other.
- **Grass and sand**: the picture repeats every few metres, so use a seamless one (its edges meet), taken
  from straight above. Its own colors are used, on the ground and on the blades of grass standing on it.
- **Bumps**: a grass or sand picture can have a normal map beside it, named with `_normal`:
  `fairway_normal.png`. DirectX style (green points down). Without one, the game's own bumps stay.
- **Size**: 2048 x 2048 is the most the game uses; bigger pictures are made smaller. Over 8192 a side,
  a picture is left out.

The Simple (cartoon) graphics quality draws the ground in flat colors, so only the ball and the flag
change there.

## Add buildings and objects

Models need version 0.46.1 or newer.

1. Save the model as a `.glb` file (in Blender: **File > Export > glTF 2.0**, format **glTF Binary**,
   compression off).
2. Put it in a folder called `buildings` or `objects` inside your mod: `My mod/buildings/pro_shop.glb`.
3. In a round, press **R**, open **Structures**, and pick it from the list with the game's own
   buildings. Place it, turn it, scale it, then press **Save for this course**. The course editor's
   **Buildings, roads** tab has it too.

| Folder | For | On sloping ground |
| --- | --- | --- |
| `buildings` | clubhouses, houses, sheds | stands level, with a foundation down to the ground |
| `objects` | statues, signs, benches, arches | stands at the lowest ground under it |

- **Size**: a model is as big as it was made, in metres, from 5 cm to 200 m.
- **Front**: glTF's front (+Z), which is Blender's front view (-Y).
- **Pictures**: PNG or JPEG inside the `.glb`. Over 2048 a side they are made smaller; over 8192 they are
  left out. Normal maps, glass, cut-outs (such as a lattice) and glowing parts work.
- **Detail**: 500,000 triangles and 200 MB at most. Over 100,000 triangles, the Mods page warns that a
  few of them can slow the game down.
- **Not used**: animation, and Draco, Meshopt, WebP or Basis compression.
- **The ball** bounces off the model's outline seen from above, up to its full height. It can't go
  through an archway unless you set `solid` to `false`, which lets it through all of the model.

**No 3D skills?** Claude can build the model from your photos with Blender and put it on the course: see
[Build something from your photos](https://bigsplashgolf.com/course-guide.html#photos). It needs version 0.46.2
or newer.

## Add trees

Trees need version 0.46.1 or newer.

1. Save the tree as a `.glb` file, as above, and put it in a folder called `trees` inside your mod:
   `My mod/trees/sabal_palm.glb`.
2. In a round, press **R** and open **Trees**. Under **Species on this course**, set a species'
   **Drawn as** to your tree and all of that species change. To change one tree, click it and set its
   own **Drawn as**. To add one, pick **Drawn as** before you click the ground.
3. Press **Save for this course**.

- **Several shapes of one tree**: put them in a folder of their own, `trees/red_oak/young.glb` and
  `trees/red_oak/old.glb`. They're one tree in the lists, and the game mixes the ones nearest each
  tree's height, so a wood doesn't look copied.
- **Height**: make it the height the tree really is, in metres (0.5 to 100). The game scales it to each
  tree on the course, from about a third to three times its size.
- **Leaves**: cards with a picture of a twig, see-through round the leaves (alpha mode Mask or Blend).
- **Detail**: aim for 5,000 to 30,000 triangles. A course can have thousands of trees, so the game
  makes simpler copies for trees further off. Over 50,000, the Mods page warns it can slow the game down.
- **Seasons**: a mod's tree keeps its own colors all year. Set `seasons` to `true` and its leaves turn
  in the fall, on species that lose their leaves. The tree designer's leaf color works on leaf cards.
- **The ball** hits the tree's trunk and crown, sized to fit your model.
- **The woods beyond the course** keep the game's own trees.

Without the mod, the species' usual tree is drawn.

## Add tall grass

Tall grass needs version 0.46.1 or newer. This is the grass of the deep rough and
the wild places. For the mown grass, see **Change the mown grass**.

1. Model one clump, save it as a `.glb` file, as above, and put it in a folder called `grass` inside your
   mod: `My mod/grass/dune_fescue.glb`.
2. In a round, press **R** and open **Grass**. Under **Add a plant**, pick yours. In a few seconds it grows where the
   course's tall grass does.
3. Set how thick, how tall and what color it is, and which other plants grow with it, then press **Save for
   this course**.

It's also in **Course builder > Grass biomes**, to make a mix you can use on any course.

- **Several clumps of one grass**: put them in a folder of their own, `grass/fescue/a.glb` and
  `grass/fescue/b.glb`. They're one grass in the lists, mixed as it grows. Two or three look far less copied
  than one.
- **Height**: make it the height it really is, in metres (0.03 to 4). Each clump grows from four fifths to
  six fifths of that.
- **Blades**: model them, or use two or three crossed cards with a picture of grass, see-through round the
  blades (alpha mode Mask or Blend).
- **Detail**: aim for 200 to 2,000 triangles. A course grows thousands of clumps, so the game makes simpler
  copies for those further off, and uses 5,000 triangles at most up close. Over 5,000, the Mods page warns it
  can slow the game down.
- **Wind** bends it, more toward the tip. You don't need to animate it.
- **The ball** lies and flies as it does in the game's own tall grass.

Without the mod, the game's own tall wild grass grows in its place, at the same height.

## Change the mown grass

Blades for the mown grass need version 0.46.1 or newer.

The greens, fairways and rough are drawn in two layers: a picture on the ground, and close to you, blades
standing on it. To change the picture, see **What you can replace**. To change the blades, model a small
square patch of them:

1. Save the patch as a `.glb` file, as above, named for the cut it replaces.
2. Put it in a folder called `turf` inside your mod: `My mod/turf/fairway.glb`.
3. Start a round. It's on every course while the mod is on, with nothing to place or save.

| File name | Replaces the blades of | Height |
| --- | --- | --- |
| `green` | the greens | 0.2 to 1.5 cm |
| `fringe` | the fringe around the greens | 0.3 to 3 cm |
| `fairway` | the fairways and the tee boxes | 0.3 to 3 cm |
| `first_cut` | the first cut, beside the fairways | 0.5 to 6 cm |
| `rough` | the rough | 2 to 25 cm |

- **The patch**: square, 10 cm to 1 m a side (the rough: 20 cm to 1 m), with its blades spread evenly
  right to the edges. It's laid edge to edge like a tile, turned at random. The game's own are 20 cm. The
  rough's patches are scattered instead, so they overlap a little.
- **Blades**: model each one as a thin strip of its own. Cards with a picture of grass can't be used here.
- **Color**: the blades take the color of the grass they stand on, stripes and all, so they match where
  they stop. The model's own colors and pictures aren't used. To change the color, use the grass designer
  or a picture.
- **Detail**: 100 to 500 blades and 500 to 2,000 triangles in a 20 cm patch, and in step with its size.
  Thousands of patches are on screen at once. Over about 2,500 triangles in 20 cm (or 30 cm of rough), the
  game thins the patch out and the Mods page warns about it.
- The game's own greens and fairways have no blades unless you turn them on in the grass designer, so
  adding them costs some speed.
- The ball rolls and bounces as before.

**An example to copy**: [example-turf.zip](https://github.com/socman1984-hub/BigSplashGolf/raw/main/docs/mods/example-turf.zip)
has blades for all five. Unzip it into your mods folder, then change the files in Blender or delete the ones
you don't want. Without a 3D program, change the numbers (height, width, lean, how many) in
[the script that made it](mods/make_example_turf.py) and run it with Python.

## Describe a model

To change a model without exporting it again, describe it in `mod.json` by its file name:

```json
{
  "name": "Village set",
  "models": {
    "pro_shop": { "name": "Pro shop", "width": 14, "turn": 90 },
    "rose_arch": { "name": "Rose arch", "solid": false },
    "red_oak": { "name": "Red oak", "seasons": true },
    "dune_fescue": { "name": "Dune fescue", "height": 0.6 }
  }
}
```

| Field | What it does |
| --- | --- |
| `name` | its name in the game's lists |
| `width` or `height` | its size in metres; the rest follows in proportion |
| `turn` | degrees to turn it, if its front faces the wrong way |
| `sink` | metres to lower it into the ground |
| `solid` | `false` lets the ball through (not for trees or grass) |
| `seasons` | `true` turns a tree's leaves with the seasons |

For trees or grass in a folder of their own, use the folder's name; it's for all of them.

A course remembers a model by its mod's folder and its file name, so don't rename either afterwards. The
model itself isn't copied into the course. Without the mod, a building shows as one of the game's own
of about its size, a solid object as a plain block, one the ball goes through not at all, a tree as the species' usual one, and tall
grass as the game's own.

## Name it

`mod.json` in the folder is what the Mods page shows. All of it is optional:

```json
{
  "name": "Autumn links",
  "author": "Your name",
  "about": "Brown fairways and a lettered flag."
}
```

## Share it

On the Mods page, under **Share mods**, pick a mod (or all of them) and press **Save as a zip**.
It saves the zip in Documents/Big Splash Golf/Shared for you to send. The Online backup page has the same button.

To open a zip someone sent you, leave it in Downloads or put it in Documents/Big Splash Golf/Shared, pick it under
**Share mods** and press **Add its mods**. A zip made by hand works too. Only `mod.json`, pictures and models
the game can use are taken from it. If you have a different mod of the same name, the game asks what to do:
**Replace mine** moves yours to a folder beside the mods folder, **Mods replaced**, so nothing is lost.

Only share pictures and models you made or are allowed to pass on: many
models on the web don't allow it. If you share a course with your models on it, send the mod too.

When you host an online game you don't need to send anything: the players who join get what they're missing
from your game, and see the course as you do. What goes is:

- the buildings, objects, trees and tall grass that are on the course you're hosting (not the rest of the mod)
- your pictures of the flag, the grass and the sand, your ball for anyone without one of their own, and your
  blades on the mown grass, from the mods that are ticked
- those mods' `mod.json`

A mod can't send anything else: only `mod.json`, PNG and JPEG pictures and `.glb` models are accepted, up to
500 files and 500 MB together, 200 MB for one model and 64 MB for one picture. Each player's own mods stay as
they are. The host's are kept in a folder beside theirs, **Mods received**, one for each course, and the Mods page
can delete them. After the online game that course keeps the host's models, but not their pictures. Under Join a
game on the Online page, **The host's mods** sets whether to get them, be asked each time, or play without them.

## If it doesn't show

- The Mods page says what each mod changes. A picture listed as **Not used** has a name the game doesn't
  know: check it against the table.
- Press **Look again** after adding files while the page is open.
- A model that can't be used is listed on the Mods page with the reason.
- A picture that can't be read is skipped, and the game's own is used. The Mods page names it.
