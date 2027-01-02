# Create a course: the sandbox plan

Status: plan only (27 December 2026). Nothing here is built or tried yet.

Players make their own golf course without satellite images, LiDAR or map data, then play it. The game
can generate a full course as a starter, and everything it makes can be changed.

Mock-ups of the main screens: [course-sandbox](course-sandbox/README.md).

## 1. Starting a course

1. **Pick the land:** parkland, links, desert, mountain, pine forest, tropical, heathland, or flat and
   empty. Sliders for hills, water and trees.
2. **Pick the golf:** 1, 3, 9 or 18 holes, par, length, difficulty.
3. **Pick a layout:** several are shown as small maps. Choose one or roll again.
4. **Change it:** lock the holes you like and re-roll the rest, or edit by hand.
5. **Play it** at any time, from any spot.

"Flat and empty" is for people who want to do it all themselves.

## 2. The views

The same course and the same tools in every view. Keys 1 to 5 switch, and the view goes to the spot you
were working on. What was selected stays selected.

| View | What it's for |
|---|---|
| **Top down** | The main editing view: straight down, north up or turned so the hole plays up the screen. Zoom from the whole course to one bunker. |
| **Angled 3D** | Fly round at any height. Shaping hills, and seeing how the holes sit together. |
| **First person** | Stand on the ground at eye height and walk. Checking elevation: what's blind, what's uphill, how deep a bunker is. |
| **Golfer's view** | The camera a round uses, from any tee, landing spot or bunker. Next and Previous step through tee, landing area, approach and green. |
| **Flyover** | The hole flown from tee to green. |

**Split screen:** top down on one side, first person or 3D on the other. Drag a fairway edge on the map
and watch it change from the tee. A marker on the map shows where the other camera stands and which way
it looks; drag the marker to move it. **Walk here:** right-click anywhere on the map to stand there.

If two live views cost too much on slower PCs, the second one redraws only when an edit ends.

## 3. Seeing the layout properly

Each of these is a tick box. They work in the top down view, and in 3D where it makes sense.

**Distances**
- Yardages from each tee, to and over each bunker and pond, and to the front, middle and back of the green
- Rings every 50 yards from the tee or the green
- A tape measure between any two points, with the height difference and "plays like" distance
- Fairway width where drives land
- Your own club distances drawn on the hole

**Height and slope**
- Contour lines, with the spacing you choose
- Height colors, low to high
- Slope heatmap, with arrows showing which way a ball would roll
- **Side profile:** a strip under the map with the ground cut from tee to green. Drag its line to raise or lower the land
- **What you can see:** shades everything hidden from where you stand, so blind shots show at once
- Height under the cursor, all the time

**Layout**
- Hole numbers, center lines, and the walk from each green to the next tee
- Where drives of different lengths land
- Safety zones, where one hole's shots could reach another hole
- Grid and snapping, on or off
- Sun and shadow at any time of day

**Showing and hiding:** trees, water, grass, buildings, paths and labels each have a switch. "Shapes only"
shows plain colors with nothing on top. "Fade trees" leaves them see-through, so fairways under them can
still be edited.

## 4. Making and adjusting holes

**Draw one line, get a hole.** Drag from tee to green, and the tees, fairway, green, bunkers and tree gaps
appear. Click the line to add a bend. Everything on the hole follows.

**Every shape adjusts the same way** (fairway, green, fringe, bunker, tee, pond, rough):
- Click to select it, drag to move it
- Handles on its box to stretch, shrink and turn it
- Drag any part of the edge to push it in or out. No need to hit a tiny point
- **Push and pull brush:** nudges an edge like clay, with the brush size you choose
- **Add and cut brushes:** paint more fairway on, or rub some away
- Fairway width handles along the center line: wider here, tighter there
- Smooth, roughen, copy, mirror, delete
- Join two shapes, or split one (a double fairway, for example)
- Exact numbers for size, width, height and angle, for those who want them
- Exact points, under Advanced

**Ready-made pieces:** green shapes, pot and sprawling bunkers, tee boxes, ponds. Drop one in, then adjust.

**The land adapts.** Greens get a gently sloped pad, bunkers dig in, ponds find their level, streams run
downhill and trees keep clear of play. "Leave the land alone" switches it off for any one shape.

**Greens get their own close-up:** tiers, ridges and tilt, slope colors, pin spots, and test putts.

**Locking:** lock a shape, a hole or the land so it can't be moved by accident.

**Undo and redo** for everything, a list of recent changes to go back to, and automatic saving.

## 5. Selecting areas

For forests, tall grass, flowers, hills, water and anything else that covers ground.

**Ways to select**
- Box, circle or freehand loop
- Point by point, for exact outlines
- Paint the area with a brush
- Fill: click an empty space between holes to select all of it
- By kind: all rough on this hole, everything outside the fairways, all land above a height or steeper than a slope
- Add to or take from the selection, grow it, shrink it, soften its edge

**What an area can be given**
- **Forest:** a mix of species, how thick, how tall, how mixed the sizes, undergrowth, thinner toward the
  edge, clearings. Presets such as pine woods, autumn hardwoods, palms, and scattered oaks
- **Ground cover:** tall grass, heather, flowers, pine straw, sand, rocks
- **Land:** raise, lower, flatten, smooth, roll, terrace
- **Water:** turn it into a pond or lake

**Areas stay editable.** A forest remembers that it's a forest: click it later to reshape its edge or
change its trees, and it replants. "Keep clear of play" holds trees back from fairways, greens and
tee shots, by a distance you set. Single trees can still be moved, added or removed by hand.

An area can also be copied, moved, mirrored, or saved to use on another course.

## 6. Land and water

- Brushes: raise, lower, smooth, flatten, ridge, valley, mound
- Drag a contour line or the side profile to change the height
- Streams: draw a line; the width can change along it, and it runs downhill
- Ponds: set the water level and watch it fill; choose natural, stone or wooden banks
- Coastline: draw where the land ends
- Bridges and cart paths are offered where a hole crosses water

## 7. Checks while you build

Quiet notes at the side, never blocking. Each has **Show me** and, where possible, **Fix**.
- A green too steep to hold a putt, or with no fair pin spot
- A hole that plays into another one
- A blind tee shot or a forced carry too long for that tee
- Trees across the line of play
- A missing tee, pin or hole number; a long walk between holes

## 8. Test, play, share

- **Hit from here:** a test shot from any spot in any view, then straight back to editing
- Play one hole, or the whole course
- Par, yardages, stroke index, scorecard and a suggested name made automatically
- Surprise me: re-roll one green, one hole or the whole course
- Hole templates: island green, Redan, Biarritz, Cape, drivable par 4
- Share a course, and remix someone else's, crediting the original
- Fantasy land later: volcano, canyon, floating islands, backyard par 3
- Later: describe a course in words to set up the generator

## 9. Keeping it easy

- About six tools on screen: Hole, Shapes, Land, Water, Areas, Objects. The rest appears when something is selected
- **Layout presets** so nobody has to learn every tick box: Design, Elevation, Distances, Clean
- Every choice is a dropdown, every on/off a tick box
- A two-minute guided first hole
- Works with mouse and keyboard first, gamepad later

## 10. What it builds on

- The driving range already writes its own course folder, and the game opens it as a course
- The web code can already make greens, fairways and ground from tees, pins and aim points
- The course editor has a top down map, shape drawing, tree areas and forests
- The in-round designer (R) has ground brushes, trees, water, buildings, fences and roads
- The game has a slope heatmap, a flyover, "plays like" distances and saved club distances

**Mostly new:** the generator, the easier handles and edge brushes, split screen, the side profile, the
"what you can see" shading, and quick redrawing after greens, bunkers and water move.

## 11. Order

1. **Proof.** One generated hole, playable in the game. Also measure how fast a moved green, bunker and
   pond can be redrawn, because the live views depend on it.
2. **Generator.** 9 and 18 holes in three land types, edited with today's editor. Could be released.
3. **Sandbox editor.** Top down, first person and 3D views; adjustable shapes; area selection with
   forests; distances, contours, slope and side profile; undo; Hit from here. Could be released.
4. **Better seeing.** Split screen, what you can see, safety zones, checks with Fix.
5. **Extras.** More land types, templates, sharing, remixing, contests, fantasy.

## 12. Risks

- **Redrawing speed.** Shaping the ground redraws only the part touched, but turf edges, bunkers and water
  need the same. Fallback: a simpler preview while dragging, full detail when the mouse is let go.
- **Generated courses feeling the same.** Generate many, score them on variety, walking distance, safety
  and slope, and show only the best few.
- **Too many controls.** The presets and six tools above; everything else under Advanced.
- **Large forests.** Moving one replants many trees. Show the outline while dragging, replant on release.
