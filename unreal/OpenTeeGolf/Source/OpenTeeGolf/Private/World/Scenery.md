# Automatic course scenery

The Unreal runtime builds these details when it loads a folder export. Both
loading paths capture the original aerial photo in `LoadPictures` and place
the objects after the ground, trees, buildings, paths, pools and bridges.
Use `-noscenery` to skip the new forest-edge instances, tee furniture,
wildlife, shot wear, blade contact, mowers and water response. The independent lighting, yard and bridge
changes remain active. The driving range and Simple mode skip the survey.

## Comparing course graphics

Close the editor and run `python unreal/tests/course_views.py` from the repository
root against local exports of Majestic Springs and Banff Springs. For one course
use `--course Majestic_Springs_Golf_Club`. Use `--month 4` for April, for example.
The cameras use centimetres in the original exports. A different map extent or
elevation origin will require new targets in `VIEWS`.

For closer foliage checks run `python unreal/tests/course_views.py --forest --profile`.
At Majestic Springs, compare the woodland edge (`wood`), sunlit foliage
against shaded branches (`shrub`) and crown shapes against the sky (`grove`).
The Banff ridge shows how the needles look against the distant forest.
Compare the same month, clock and quality settings in both runs.

For turf checks run `python unreal/tests/course_views.py --turf --profile`.
On the first hole at Majestic Springs, check the fairway stripes from
above (`landing`) and along the line of play (`approach`, `fairway`).
Check the first cut and distant rough for sparkle at `seam`, the leaf
detail at `lie` and the unstriped green at `putt`.

The lit ground and blade materials share a 5.1 m mowing cycle on fairways
and 1.2 m on greens. Each cycle includes both directions of travel.
The colour and sheen fade together when the camera can no longer resolve
the width of a pass. `OTG.Mow.Fairway` and `OTG.Mow.Green` control strength.
Rebuild both ground and blades together with `build_course.py` using
`OTG_RUNTIME=1`, `OTG_ONLY=grass` and `OTG_SCRIPT_DIR` pointing to the
directory containing both Python scripts. This reuses the existing meshes.

### Tee box comparisons

Run `python unreal/tests/course_views.py --tees --profile` and repeat with
`--weather rain`. Check the tee from behind the ball (`tee`, `address`),
the paint and fittings (`marker`), the torn turf and sand fills (`divots`),
and the perimeter cut (`cut`, `pad`). The test lowers the free camera floor
for close-ups in that session. Add `--oldfurniture` to check the original
procedural markers on builds that have the separate furniture set.

Use `OTG_RUNTIME=1`, `OTG_ONLY=teebox` and the same `OTG_SCRIPT_DIR` as
above to refresh the ground, shared fairway blade material, `M_TeeFinish`
and `M_TeeWear`. Tee passes use a 2.1 m cycle aligned to the mowing map.
`OTG.Mow.Fairway` still controls stripe strength. Tee wear keeps the
existing decal count and uses the weather collection to darken wet repairs.
The marker finish applies to the procedural furniture set.

### Greens and fringe

Run `python unreal/tests/course_views.py --greens --profile` and repeat with
`--weather rain`. Check the putting surface at `grain` and `putt`, the sightline
at `pin`, the two edges of the collar at `collar` and `fringe`, and the approach
at `green`. Majestic Springs has green stripes disabled. Its putting surface
should have fine directional grain without alternating straight bands.

Use the grass rebuild above with `OTG_TURF_ONLY=green,fringe` to refresh the
ground and those two blade materials. The green distance field controls the
inner cut and the direction of the collar finish. The course's grass maps,
blade settings, ground heights and ball physics are unchanged.

### Cart paths

Run `python unreal/tests/course_views.py --paths --profile` and repeat with
`--weather rain` or `--weather storm`. Check the shoulders and aggregate at
`stone`, the low stretch at `lane`, runoff at `rise` and the curve at `trail`.
Use the same weather preset in each pair of performance captures.

Rebuild the terrain and elevated asphalt together with `build_course.py`,
`OTG_RUNTIME=1` and `OTG_ONLY=paths`. The lit material uses the existing
path distance field to follow the shoulders and the existing weather collection
to fill and dry shallow depressions. At the default `OTG.Weather.WetLook`
of 0.4, sustained 3 mm/h rain saturates the surface. The `Rain` parameter
drives ripples separately so standing water can remain after the rain stops.
This changes shading only. Ball response and the collision surface stay the same.

### Bunkers

Run `python unreal/tests/course_views.py --bunkers --profile` for six
Majestic Springs views, then repeat with `--weather rain`. Check the
maintained turf cut and exposed soil at `lip`, the falloff of rake marks up the
bank at `face`, and the grains between the teeth at `rake`. Compare the
whole outline at `sand`, `fairway` and `green`. Wet sand should look
more compacted in low spots and still have some texture.

Rebuild the lit ground with `build_course.py`, `OTG_RUNTIME=1` and
`OTG_ONLY=ground`. The material derives the cut from the bunker distance
field. Sand grain and debris affect the shading inside the cut. The terrain
heights and the ball's surface map stay unchanged. `BunkerEdge` controls the width of
the blend in metres. The course's selected sand maps and scale still
control the grain and rake pattern.

### Ponds and shorelines

Run `python unreal/tests/course_views.py --water --profile` and repeat with
`--weather rain`. Add `--bunkers` to check both areas in one load. Look at the
wet earth and gravel at `edge`, driftwood and grasses at `shallows`, the transition
through the waterline at `bank` and `shore`, then reflections at `pond` and `surface`.

Rebuild the editor for water and plant changes. The natural ponds share
one Easy Waterscape simulation. The bank uses the ground material rebuild
above and reuses the bed textures. The course designer's edge and bottom
choices still apply. Bank sedges use fewer blade segments in the distance.

### Timing captures

The script uses the editor game at 1600 × 900 with calm weather, no clouds,
16:30 and October by default. It saves frames, logs and `timings.json` in
`Saved/CourseViews/<timestamp>`. Each measurement covers about 180 frames
before screenshot readback. It measures elapsed time per frame, including CPU
and GPU work. Keep graphics settings and course versions the same and repeat
the run with warm caches before attributing timing differences to a change.
The fixed step advances simulation time independently of the rendering rate.

Rebuild the editor target for changes to seasonal colour, forest edges and
shore plants. To refresh just the terrain materials, run `build_course.py`
through the Unreal Python commandlet with `OTG_RUNTIME=1` and `OTG_ONLY=forest`.
This updates both the course ground and the distant landscape.

For rough colour changes, use `OTG_RUNTIME=1`, `OTG_ONLY=rough` and set
`OTG_SCRIPT_DIR` to the absolute path of the repository's `unreal` directory.
This rebuilds the ground, rough, clump and distant rough materials together.
`open_rough_colour` uses the existing grass patches, forest cover, distance
to water and wetness. Compare the Banff fairway edge with the Majestic
Springs bunker and pond to check the blades, distant ground and damp banks.

## Site selection

* `OTGScenery.cpp` keeps a scalar vegetation score per roughly 4 m cell,
  capped at 1024 square. It lives in CPU memory so the tree designer can
  refresh the forest edge. The ground shader still uses the same mask packs.
* `OTGRegionalEnvironment.h` estimates the growing environment from location,
  elevation, relief, sea, tree density and aerial colours. Course names can
  supply desert or links evidence. Round weather remains independent.
  The survey logs its choice and evidence under `Scenery:`. To preview
  a different profile, pass `-otgregion=parkland` or use one of the other
  keys below. This does not rewrite the export or change shot physics.
  * `parkland` is the fallback, with ryegrass and broadleaf woodland.
  * `alpine` favours conifers, granite colours and cooler light.
  * `warm` favours Bermuda grass, palmettos and humid air.
  * `desert` exposes dry soil between sparse plants and agave rosettes.
  * `links` has pale fescue, exposed sand and wind-leaning grass.
  * `pacific` uses weathered rock, coastal grass and low spreading
    Scots pines as stand-ins for cypress where the meshes are installed.
* The survey supplies default turf blends and adjusts unmanaged vegetation,
  rocks, haze and dew. Rebuild the regional ground and rock materials with
  `OTG_RUNTIME=1` and `OTG_ONLY=region` in the Unreal Python build.
* `OTGTreeHabitat.h` estimates maturity and stress from tree height, species
  and location. This keeps leaf colour, ground cover and fallen wood related
  across rebuilds. Explicit leaf colours in the designer take priority.
* `OTGCourseTrees.cpp` uses the aerial vegetation survey to darken groups
  of broadleaf trees. Automatically selected models vary in width along
  their shorter horizontal axis. Their height and collision radius stay
  fixed. The shrub and conifer settings reuse existing leaf material slots.
  Saplings take their parent tree's colour channels and start fully visible.
  If the exported tree lists disagree, the game draws the exported models
  without generating saplings or other details that require matched trees.
* In seasonal climates, neighbouring broadleaf crowns tend to turn together.
  Unmanaged turf takes on stronger seasonal colour than the maintained
  rough. The grass and its bed use the same tint. Photo colours and manual
  hue, saturation or brightness changes override it. The survey offsets the
  month by six months south of the equator.
* `OTGForestEdge.cpp` fits low soil mounds, branching roots and patches of
  curled leaves or needles to the ground at mature trees. These are visual
  instances with no effect on the lie or ball physics. `M_RootBark` uses
  the free shrub pack's bark and normal maps along each root. Without the
  pack, roots use their mesh colours. Saplings reuse the
  nearby adult model and its material overrides. Sapling groups and tapering
  shrub patches occupy openings on the wild side of the rough. Sparse
  courses use low scrub on unmown sites. Missing optional plant packs
  leave out those models.
* `OTGCourseFarLand.cpp` samples the photo around ordinary building
  footprints on any course. The landmark hotel and clubhouse models
  keep their own footprint checks.
* `OTGTraffic.cpp` reads `play.json` roadNetwork or estimates continuous
  road segments from the asphalt layer of older courses. It rebuilds
  after designer road edits. Only usable stretches of at least 75 m get
  traffic. `OTGTrafficFlow.cpp` assigns a shared queue to each detected
  intersection and checks oriented footprints for moving and parked vehicles.
  Traffic watches the cart's projected path and leaves a gap in a queue.
  These checks don't affect the ball. Set `OTG.Traffic 0` to hide moving cars
  or `OTG.Traffic.Left 1` before loading to switch driving sides.
  The round stores wheel strokes in `OTGCartTracks.cpp` and projects nearby
  tiles using `M_CartTracks` (regenerate with `OTG_ONLY=carttracks`).
  New exports preserve one-way travel order and lane count. The cart uses
  the golf cart body, wheel and four hubs from `BigSplashCars/Drive`.
* `OTGAmenities.cpp` starts at each hole's back tee and prefers sites near
  paths. Tee signs show hole and par. Posts are red at 100 yards, cream at
  150 and blue at 200, measured horizontally to the green centre. Steep
  sites, trees, other objects or maintained turf can suppress a placement.
  Rakes follow bunker contours. Parked carts are our own (SM_BS_GolfCart, unreal/make_cars.py):
  by some tees, and a row at the path or car park beside the clubhouse.
  Wooden bridges from the bridge designer have weathered boards and capped
  posts. Their layout, rail settings and collision remain under designer control.
  The signs, benches, ball washers, bins, rakes, posts and tee markers are the
  Big Splash set (SM_BS_*, design/course-furniture, unreal/make_furniture.py),
  tinted per instance with the region's timber and paint. Without the set, or
  with `-oldfurniture`, the plain shapes are drawn instead.

## Tee boxes

The tee detail pass uses the hole's first distant aim point or the green
centre to align marker pairs and groups of divots. Markers keep the tee
colours and positions from the round. With the procedural set, the survey
selects timber drums, coastal blocks, turned domes or stone plinths. Signs and benches use the
same regional timber and paint colours. Simple mode and `-noscenery` retain
the original spherical markers.

The tee mask limits divots, sand fills, snapped pegs and clippings to the
cut surface. Nearby tee positions share a single scatter. Par 3s have
more groups of iron strikes. Bench and washer wear follows the actual
fixture placement. Set `OTG.Grass.MownWear` before loading the course to
adjust wear from 0 to 2. Zero also skips the loose debris.

The three runtime materials are built by the full asset pass or by running
`build_course.py` with `OTG_RUNTIME=1` and `OTG_ONLY=tee`.

* `M_TeeWear` projects colour onto the turf through DBuffer decals, keeping
  the grass normals and wetness. Contact shade uses the same material.
* `M_TeeFinish` shades procedural timber, paint and hardware separately.
  Grain follows each instance and rain darkens the wood and lowers roughness.
* `M_GolfBall` shades the sphere with staggered rings of dimples and a
  short alignment line. Dimple detail fades as the ball gets smaller on
  screen. The active ball's contact shade stays off during flight.

## Weather and movement

The existing sky and sun controls drive cloud shadows and the low-angle
light balance. The flag, foliage and grass share gusts. Tidewright adjusts
ripple strength and wave height relative to the original settings. Easy
Waterscape ponds share their first simulation. Wave updates are limited to
meaningful shifts in wind or rain. Circling birds and feeding hares are
cosmetic. Scenery does not write the export, modify lies or add ball colliders.
Reload the course after editing tee locations, surface masks or structures to
recompute furniture placement.

## Activity during play

* A descending iron or wedge strike tears the turf just ahead of the ball.
  A low driver off a tee and a putt leave it intact. The first landing
  uses speed into the local slope and turf wetness to size a pitch mark
  on the green. Grazing chips can leave the grass intact. A bunker escape
  throws a low fan and a higher spray of grains. Landings kick up a smaller
  splash. Clumps disappear on contact with the bank. Shots share a pool of
  30 fragments and up to 512 marks, cleared on course unload. The ground
  material draws the six closest marks within 36 metres of the camera.
  Bunker strikes add shoe prints and rake furrows where the surrounding
  sand allows. Replaying a shot does not stamp another mark.
* The ball flattens rake lines in sand and pushes loose grains to the sides.
  On damp mornings it wipes dew from greens, fairways and tees. Each effect
  keeps eight recent segments up to three metres long, split at bends,
  reversals and hops. They use the recorded contact samples even when the
  player skips the flight. No surface or shot physics change.
  After heavy rain shallow puddles appear on flat, poorly draining patches
  and fade as the turf dries. Rebuild ground and mown blade materials with
  `OTG_RUNTIME=1`, `OTG_ONLY=grass` and `OTG_TURF_ONLY=green,fairway`
  in the same script environment as make_assets.ps1.
* `MPC_Wind` supplies the ball position and most recent torn patch
  to the near-field procedural blades. Roots stay planted. Distant blades
  and third-party grass keep their own materials. Use `OTG_RUNTIME=1`
  and `OTG_ONLY=living` to rebuild the contact and impact materials.
* Pairs of mallards swim on surveyed lake routes, with periodic departures
  and landings. Outside hot and dry climates the month and hemisphere
  determine broadleaf color and autumn leaf fall. Use -otgmonth=10 for
  October. Designer colors take priority. Groundskeepers supervise mowers
  in open rough on dry mornings. Mowers stop near the camera. Up to four
  pairs of golfers appear on other fairways, 72 to 295 metres away.
  All of these are cosmetic. Sun, heat, wind and humidity adjust how
  rapidly surface sheen dries after rain without changing ball physics.

## Visual checks

In a development build on Majestic Springs hole 1, run `OTG.Round.Drop 54`
and `OTG.Round.TestShot`. After the flight use `OTG.Scenery.Inspect strike`
or `OTG.Scenery.Inspect landing` to look at the latest mark of each kind.
Use `OTG.Scenery.Inspect pond` or `OTG.Scenery.Inspect mower` on a course
with those features. See `Course activity:` and `Shot wear:` in the log.

For a repeatable bunker check, launch Majestic Springs with `-practice`
and `-pin=Saturday`. Use `OTG.Practice.Drop 193 -168` and then
`OTG.LM.TestShot 10 1 0 150 0`. Check for a short hop followed by a groove
ending at the ball. From `OTG.Practice.Drop 195 -169`, try
`OTG.LM.TestShot 39 34 0 5800 0` for the spray and green landing.
For dew, set `OTG.Round.Time 6.5`, use `OTG.Practice.Drop 201 -187`
and `OTG.LM.TestShot 6 0 0 30 0`. The lane should disappear at midday.
Enable `LogTemp Verbose` to see segment starts and dew strength.

Use the same `-shotpos`, `-shotrot`, `-shotfov` and `-fixedclouds` for repeat
views. Try `-weather=calm` and `-weather=windy` and use `OTG.Round.Time 7` or
`OTG.Round.Time 18` during play. Inspect the log for `Scenery:`, `Amenities:`,
`Tee wear:`, `Forest edges:`, `Tree habitat:`, `Wildlife:` and `Scenery wind:`. The normal full export logs
seven packed masks (fairway, green, tee, bunker, fringe, path and road).
Check the transition under a tree in native grass and at the edge of a
maintained cut. Look uphill and downhill for gaps beneath roots. The forest
floor reuses a single ground sampler for all three cover channels.

For the elevated shadow regression, start Majestic Springs on hole 1 with
calm weather and automatic sun direction. Run
`OTG.Round.LookAt 101000 123500 1740 17500 4320 -72` with
`r.ContactShadows 1`. Inspect the slopes beside the pond, across the
bunkers and along the cart path. They should have no stepped dark patches.
The sun uses mapped tree shadows and passing cloud shade. Its screen-space
contact trace stays off because it mistakes distant turf for an occluder.
