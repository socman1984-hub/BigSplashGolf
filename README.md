# Big Splash Golf

> **⚠️ ALPHA:** Big Splash Golf is new and still changing fast. Expect bugs and rough edges, and
> please report problems on the [Discord](https://discord.gg/YNsyWkCayd) or as a
> [GitHub issue](https://github.com/socman1984-hub/BigSplashGolf/issues).

A free, open-source golf simulator built in **Unreal Engine 5**. It turns **any golf course mapped
in OpenStreetMap** into a playable 3D course, with real terrain, woods, water and live weather, for
the **FlightScope Mevo+** and other launch monitors. Ball flight, bounce and roll come from
[OpenFairway](https://github.com/digitalhand/uopengolf/tree/main/Plugins/OpenFairwayPhysics),
calibrated to launch monitor data.

Big Splash Golf is open source: you can use, study, change and share it. It has two licenses:

* **The Unreal game** (`unreal/`) is under the **Mozilla Public License 2.0** (see
  [unreal/LICENSING.md](unreal/LICENSING.md), which also lists what it doesn't cover). If you share a
  version, these files and your changes to them must stay open. Your own separate files don't have to.
* **The course helper and web version** (everything else) are under the **GNU GPL v3** (see
  [LICENSE](LICENSE)). Any version you share must stay open source under the same license.

**Website:** https://bigsplashgolf.com/ · **Discord:** https://discord.gg/YNsyWkCayd · **Facebook group:** https://www.facebook.com/groups/bigsplashgolf

## Download and play (Windows)

1. Download the **installer** (the file with `Setup` in its name) from the latest release on the
   [Releases page](https://github.com/socman1984-hub/BigSplashGolf/releases) (about 1 GB), or use
   the download button on the [website](https://bigsplashgolf.com/).
2. Run it. No account and no admin rights are needed. The first time, Windows may say
   **"Windows protected your PC"**: choose *More info → Run anyway*.
3. Start Big Splash Golf from the Start menu or desktop shortcut. On its first start it downloads
   its scenery (about 3 GB) and restarts once.

The game checks for a new version when it starts and updates itself, downloading only what changed.

> Some older releases (the ones whose zip ends in `-win-x64.zip` without `Unreal` in its name) are an earlier browser-based version
> that is no longer developed. Don't download those: get the installer above.

### What you need

* Windows 10 or 11, 64-bit
* A graphics card from the last few years (DirectX 12). Slower PCs and laptops can use the
  **Simple (cartoon)** graphics quality, which also runs on DirectX 11.
* A few GB of free disk space
* An internet connection to build courses (playing a built course works offline)
* A launch monitor to hit real shots (optional): see below. You can also play with the built-in
  test shots (**Space** or **T**).

On Linux there is an older, untested
[0.29.1 test build](https://github.com/socman1984-hub/BigSplashGolf/releases/tag/unreal-v0.29.1-linux)
that doesn't update itself.

## Getting started

1. **Build a course.** Open the **Course builder**, find a course on the world map (all ~40,000
   courses mapped in OpenStreetMap are on it) or search by name, and build it. You can keep
   playing while it builds. The game's **How to** tab and the
   [course guide](https://bigsplashgolf.com/course-guide.html) walk you through
   building a course and changing it afterwards.
2. **Connect your launch monitor** (below).
3. **Tee off.** Pick your course, players, tees and weather, and press **Start**.

Your courses are kept in `Documents\Big Splash Golf\Courses\`. (If you first played before version 0.47.0, they
stay where they were, in `Documents\OpenTeeGolf\Courses\`.)

### Explore by golf cart

In the development build, press **E** when you're ready to hit in an offline round or
on-course practice. You can also choose **Drive golf cart** from the pause menu.
**W/S** drive and reverse, **A/D** steer, and **Space** brakes. The arrow keys work too.
Press **V** for the driver's seat or chase view, hold the right mouse button to look around,
and press **R** to reset the cart. **E** or **Esc** returns you to the same shot.
Launch monitor shots are ignored while driving.

In the driver's seat, hold the right mouse button and look down to see the
pedals, or use the right stick with the gamepad add-on. Release to centre
the view. Rain collects on the windshield. **B** cycles the wiper from
automatic to slow, fast, off and back to automatic. The blade finishes
its sweep when switched off. Press **E** or **Esc** again to skip the exit
animation.

**L** toggles the lights, **Z/X** signal a turn, **H** sounds the horn and
**P** operates the parking brake. **M** toggles the mirror and **G** the GPS.
To charge, stop within 5 m of a green charging post and press **C**.
Press **P** to unplug and drive. At zero charge use **R** for a tow.

**Settings → Golf cart damage** defaults to **Realistic**. Impacts with solid
objects and vehicles add up for the round. The cart shows its condition after
the first hit. Hard knocks can pull the steering off centre, flatten a tire
and eventually cut power. Resetting or leaving the cart keeps its condition.

At 0%, press **R** to call a replacement at the ball, or **Esc** to keep playing.
The disabled cart stays on the course. You can also call a replacement later
with **E** or from the pause menu. **Cosmetic** keeps visible damage with normal
handling. **Off** hides wear and stops new damage. Both keep collisions active.

The cart leaves light tracks in grass and tread grooves in sand. Wet grass, sharp
turns at speed and hard braking leave stronger marks. Tracks last until the round
ends and don't change how the ball rolls. In **Settings**, switch **Golf cart tire
tracks** off to hide existing marks and stop making new ones. Switching it back on
restores the earlier marks. The game remembers your preference.

Traffic follows public roads and sufficiently wide roads from the course designer.
Cars stop at marked junctions, take turns and give the cart priority. Contact
with traffic or parked vehicles stops the cart. Back away or use **R** to reset.
Older exports use the shape of the asphalt to estimate the route. Re-export for the
mapped lane counts and one-way directions.

### Play against a ghost

In the development build, set up solo stroke play and open **Ghost opponent**. Choose
**Previous round**, **Personal best** or **Choose round**. You can also open a completed
stroke play round in **History** and select **Play against this round**. Your player, course,
tees, pins and set of holes need to match. Personal best uses gross strokes and leaves out
test shots, mulligans, pickups and boosted rounds.

The ghost hits alongside you by default. Choose **Taking turns** to tee off first and then
play whoever is farther from the hole. **Enter** skips a ghost shot. **J** shows or hides
the ghost. **Esc → Settings** lets you change playback, turn on **Score only** or remove
the ghost. **Tab** compares the holes you've both finished.

## Launch monitors

Pick yours in the game's **Launch monitor** panel.

* **FlightScope Mevo+ / Mevo Gen2, direct (no FS Golf):** close FS Golf, join the PC to the
  Mevo+ Wi-Fi network (**FS M2-xxxxxx**; the password is the device's 9-digit serial number), and
  choose *Mevo+ direct*. The panel shows the Mevo+ camera live to line up your ball.
* **Mevo+ through FS Golf:** in FS Golf choose its OpenConnect simulator connection, address
  `127.0.0.1`, port `921`. Close any other simulator software first; only one program can use
  port 921.
* **Garmin Approach R10:** pair it once in Windows Settings > Bluetooth & devices and close the
  Garmin Golf app. The game connects through the [10over](https://github.com/divotmaker/10over)
  bridge that comes with it.
* **Square Golf Omni / Home:** turn it on (no pairing) and close the Square Golf app and anything
  else using it. The game connects through the [allsquare](https://github.com/divotmaker/allsquare)
  bridge that comes with it.
* **Rapsodo MLM2PRO:** through the free MLM2PRO Connector.
* **Garmin Approach R50 (experimental, not yet tried with a real R50):** through the community
  [KG2L Universal R50 Connector](https://github.com/chrisk8635/R50-Universal-Downloads), an
  unofficial, unsigned program that needs another simulator program installed (its instructions
  say which). Keep that simulator closed, choose Connect on the R50 and pick it there, and run the
  connector in its muni mode (port 921).
* **ProTee VX (experimental):** through ProTee Link, with ProTee Labs 1.12.24 or newer. Download the
  [ProTee VX Open SDK](https://csc.protee-united.com/hc/en-us/articles/32807169914652-ProTee-VX-Open-SDK-Third-Party-Software-Integration-and-Support-Policy)
  from ProTee, copy `ProTeeConnector.dll` into the folder the Launch monitor panel names, and choose
  ProTee Link as the game connector in ProTee Labs. Big Splash Golf is not supported, approved or
  certified by ProTee United, and a ProTee update can stop this working. For help, ask us, not ProTee.
  Older versions of ProTee Labs can use the community
  [VX Connector](https://github.com/zonkey-acoustic/vx-connector) instead.
* **Uneekor (experimental, not yet tried with a real one):** through the community Uneekor Connector,
  sending to this PC, port 921.
* **VTrack (experimental, one player has it working):** through [rēlā](https://docs.rela.golf). Set its
  device setting to Socket Relay, turn off the simulator's Auto Launch, send to this PC, port 921, and
  search for the VTrack (rēlā opens VTrack ToolKit by itself). Then start the game.
* **Other launch monitors:** any that [rēlā](https://docs.rela.golf) supports (SkyTrak,
  GC2, Nova and more: in rēlā send to this PC, port 921), and any device or bridge that speaks the
  open [Flight Relay Protocol](https://github.com/flightrelay/spec).

If the R10, Square Golf or an FRP device connects but no shots come through, send us
`bridge-log.txt` on the Discord. If rēlā, FS Golf or another connector on port 921 connects but
no shots come, send `port921-log.txt` instead: everything the connector sent the game. Both are in
`%LOCALAPPDATA%\Big Splash Golf\Saved\Logs\`. (If you first played before version 0.47.2, the folder is
`%LOCALAPPDATA%\OpenTeeGolf`.)

## What's in it

* Every course mapped in OpenStreetMap, built on real terrain: 1 m lidar in the US and in many
  countries, global elevation elsewhere, with real tree heights, buildings, roads and car parks.
  Have better heights of your own? Add them in the course builder as a GeoTIFF and the course is
  built on those.
* Ball flight, bounce and roll from OpenFairway, with surfaces that each play their own way.
* Live weather at the course or any preset, with wind, rain, storms and the real sun position.
* A driving range, nine holes of putt-putt, local and online multiplayer, several game formats,
  round history with stats and replays, and a virtual caddie.
* A course editor and an in-round course designer to change holes, shapes, grass, trees and the
  ground itself. Every save keeps the version before it, a few KB each: compare them on the map, or
  go back to one.
* Your own AI assistant (Claude Code, Claude Desktop, Codex) can look at a course beside photos of
  the real one and fix its trees, grass, buildings and water: see
  [docs/ai-assistant.md](docs/ai-assistant.md).
* A live data feed for floor projectors, dashboards and other programs on the same PC: see
  [docs/live-feed.md](docs/live-feed.md).
* A documented connection for launch monitor apps, which can also ask where the ball is and where each
  shot finished: see [docs/connectors.md](docs/connectors.md).

The [website](https://bigsplashgolf.com/) has screenshots and what's new in each
version, and the [release notes](https://github.com/socman1984-hub/BigSplashGolf/releases) have the
full list.

## Data sources

Big Splash Golf contains no map, photo or course data. Each copy downloads what it needs, for its own
player, from free public services (details and terms in [NOTICE.md](NOTICE.md)):

* Course shapes and buildings: © OpenStreetMap contributors (ODbL)
* Elevation: USGS 3DEP (public domain), national lidar from the Netherlands, England, Scotland,
  France, Flanders, North Rhine-Westphalia, Norway, Denmark, Canada, Japan and Australia (see
  NOTICE.md), and AWS Terrain Tiles
* Tree heights: Meta & World Resources Institute canopy height maps (CC BY 4.0)
* Aerial photos: USGS/USDA NAIP (public domain) and Esri World Imagery
* Weather: Open-Meteo (CC BY 4.0)

Please don't commit built courses, downloaded imagery or caches to the repository. They contain
third-party data with their own licences; anyone can rebuild a course in a minute.

## For developers

Bug reports and pull requests are welcome, and the [Discord](https://discord.gg/YNsyWkCayd) is the
place for questions and ideas.

* `unreal/OpenTeeGolf/`: the game (Unreal Engine 5). Start with
  [the game module's README](unreal/OpenTeeGolf/Source/OpenTeeGolf/README.md), which covers the
  code's layout and how to build it.
* `unreal/OpenTeeGolf/Plugins/OTG*`: self-contained pieces you can reuse in your own project, each
  with a README: ball physics, launch monitor client, minimap, wind box, shot tracer, weather
  sound, `.glb` reader and UI kit.
* The Node.js code in the repository root (`server.js`, `lib/`, `public/`) is the **course
  helper** the game runs hidden in the background: it builds courses from OpenStreetMap, elevation
  and imagery. It is not a separate game to play.
* `unreal/`: course building, asset and release scripts.
