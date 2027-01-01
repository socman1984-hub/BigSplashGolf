# Let your own AI assistant work on a course

If you have an AI assistant that takes MCP servers (Claude Code, Claude Desktop, Codex and others),
you can connect it to Big Splash Golf and ask it to make a course look more like the real one. It runs
in its own app on your own subscription. Big Splash Golf never sees your login or a key, and it costs
nothing beyond what you already pay for the assistant.

The assistant can look at a course (its holes, the aerial photo, what the simulator has built,
photos of the real course) and change it. It cannot touch the course files: each change goes
through a tool that checks it the way the course editor's Save does.

## Connect it

**From the game (the Unreal version)**: open a course in the course editor and go to its AI
assistant tab: Connect your assistant has the buttons, in three steps. The same is in How to in the
main menu, in the lesson Let your AI assistant do it. Its buttons copy the command for Claude Code, the settings for Claude
Desktop and a request to paste to the assistant, written with your computer's own folders. That is
all you need; the rest of this section is for the web version and for doing it by hand.

The game connects the assistant by a program it starts (`mcp-stdio.js` in the game's `Helper`
folder, run with the game's own Node.js), not by an address: the game's course helper takes a
different port each time it starts. The program needs `OTG_COURSES_DIR` set to
`Documents\Big Splash Golf\CourseSources`, where the game keeps the courses it built. The game also sets
`OTG_GAME_COURSES` (the courses it plays) and `OTG_MODS_DIR` (your mods); without them the program looks in
`Documents\Big Splash Golf`. (If you first played before version 0.47.0, the folder is `Documents\OpenTeeGolf`.)

If Claude Code answers "Invalid environment variable format", the command came from version 0.46.1 or older.
Move `openteegolf` so it comes right after `claude mcp add`.

**The web version**: Big Splash Golf must be running (`npm start`, or `Start Big Splash Golf.bat`). It prints its address when
it starts: `http://localhost:8080` unless that port was taken. The tools are at `/mcp` on that
address, and answer this computer only.

**Claude Code**

```
claude mcp add --transport http bigsplashgolf http://localhost:8080/mcp
```

**Claude Desktop, and other apps that start a program**: add this to the app's MCP settings
(`claude_desktop_config.json` for Claude Desktop), with the path to your Big Splash Golf folder. This
way works on the course files itself, so Big Splash Golf need not be running.

```json
{
  "mcpServers": {
    "bigsplashgolf": { "command": "node", "args": ["C:/path/to/BigSplashGolf/mcp-stdio.js"] }
  }
}
```

**Codex and others**: any client that takes a streamable HTTP MCP server at a URL, or a stdio
command, can use the address or the command above. Their set-up has not been tried here.

## Ask it

For example:

> Make Majestic Springs look more like the real course. Find photos of it, go through it a hole at
> a time, and fix the trees, tall grass, buildings and water where the photos show the course is
> different. Tell me what you changed.

The assistant is told how to work when it connects. You can steer it: one hole, only the trees, a
photo you found.

## What it can do

| Tool | What it does |
|---|---|
| `list_courses`, `get_course` | The courses, and one in full: holes, look, buildings, water, tree counts |
| `view_course_area` | A north-up picture of a hole or any part: the aerial photo, or what the simulator has built there |
| `list_reference_photos`, `view_reference_photo` | The photos of the real course kept for it |
| `find_reference_photos`, `add_reference_photo`, `place_reference_photo` | Bring photos in from Wikimedia Commons, the course's website or any web address, and say where one was taken |
| `edit_course` | Trees and stands of trees (species, size, height), the kind and height of trees that stand already, trees taken out, car parks (drawn, reshaped or taken out), tall grass painted or cleared, rocks (a boulder, a pile such as rip-rap on a pond bank, or a line of stones such as a stacked-stone wall), buildings (new ones put up, and any that stands there changed, resized, turned, moved or taken out), fences, stone walls, roads, footbridges, the walls along a pond, the outlines of greens, fairways, bunkers, tees and ponds, pond or stream, and the course's look (green speed, grass heights, mowing, colours, species turned off). It can also put up your own 3D models and take them down (below). With `mode: "suggest"`, or when you have asked to approve changes first, the changes wait for you instead |
| `model_next`, `offer_model` | Take the next thing you said yes to having modelled, and put the finished model forward with a picture of it (see below) |
| `suggest_models` | Put anything the game has no version of (a turf fan, a sign, a windmill, a dead tree) forward to model in Blender, without a survey |
| `map_course`, `view_map_photo`, `mark_shapes`, `set_scorecard`, `order_holes`, `finish_mapping` | Map a course that has no holes on the map, from its aerial photo, before it is built (see below) |
| `survey_course`, `record_survey` | Go round the whole course against photos of the real one, a hole at a time, and put forward what differs (see below) |
| `mark_spot` | Marks where the assistant thinks something goes, before it is built. The game shows you a little map of the spot, where you say it is right or move it; the assistant reads your answer in `get_course` |
| `list_changes`, `undo_changes` | Every `edit_course` call is a change set, kept with each of its changes; any can be taken back, with those after it |
| `log_cannot_build`, `get_wish_list`, `tick_wishes` | What photos show that none of these tools can do, written out to paste into the Big Splash Golf Discord, and taken off once it's done. In the game it's on the course editor's AI assistant tab, Wish list, with Do these with Claude and Copy for Discord |
| `put_course_in_game`, `game_export_status` | Write the course out for the Unreal game (over the address only, not the stdio program) |

**Your own models.** `get_course` lists the buildings and objects in your mods folder ([make a mod](modding.md))
and what is put up on the course already. `place_model` in `edit_course` puts one up at a spot, turned and
sized as you ask, in place of the map's own building there if you want; `remove_model` takes one down.
These go straight into the game's copy of the course, so load the course again to see them. The course has
to be in the game first. This needs version 0.47.0 or newer.

**A model from your photos.** With Blender connected to the assistant as well, it can build the model too:
give it photos of a clubhouse, a barn or a sign, and it models it, saves it in your mods folder and puts it
up. First it shows you the spot on a little map in the game, so you can move it if it's wrong. The game has the steps and the request to copy: press
Build from photos in the course builder, editor or designer, or open How to at the last lesson. They're also in the [course guide](https://bigsplashgolf.com/course-guide.html#photos).

It cannot reshape the ground or move greens, bunkers, fairways and tees. That is the course
editor's work.

## See what it changed

The assistant's changes are saved into the course with your own, so the course editor keeps a
record of them and shows them apart. Open the course in the course editor: **Your AI assistant** in
the web editor's side panel, the **AI assistant** tab in the game's.

* **What it changed** lists the change sets, newest first: one for each time the assistant worked
  on the course, with its note, who made it and when. Open one for each change and the reason the
  assistant gave. Show takes the map there.
* **On the map**, while that panel is open, each change is ringed where it is: pink for what the
  assistant added or changed, red where it took something out, yellow for a change still waiting
  for you. Untick "Mark its changes on the map" to hide the rings.
* **Keep** or **Remove** under each change (in the game's course editor): Remove takes that one
  change out of the course and leaves the rest; Keep marks it as looked at. **Keep all** keeps the
  rest of a set at once.
* **Rocks** the assistant lays go in the game when you press Save in the course editor (the game
  lays them as separate stones, the same as rocks added in a round with R). A wall of boulders is stacked
  stones that lean on the bank behind them.
* **Flower beds and shrubs** go in with Save too: mounds of flowers, flower spikes, ornamental grass,
  shrubs and flowering shrubs, in the colors the photo shows. Claude adds them as part of a landscaped
  feature, such as a planted rock wall below the clubhouse, and leaves loose flowers alone.
* **Take back** puts the course back as it was before a change set. Change sets made after it go
  back too, since they were made on top of it.
* **Archive** puts a change set away from the list (and off the map), to keep it tidy; the
  course is not changed. **Archive the N taken back** does it for every set taken back, and
  **Show archived** brings them up again, each with Unarchive.

## Approve each change first

Tick **Ask me before each change** in that panel, for the course. From then on the assistant's
changes are checked and kept under **Waiting for you**, and nothing on the course changes until
you press Apply (or Apply all). Skip drops one. The assistant is told its changes are waiting, so
it should say so and not that the work is done. The assistant can also choose this itself for one
call (`mode: "suggest"`), for instance when you ask it to "suggest, don't change".

Applying and taking back change the saved course, so the editor asks you to save your own unsaved
changes first, then loads the course again.

## Map a course that has no holes on the map

The game builds courses from OpenStreetMap. Some have only their boundary there: no tees, fairways or greens, and no
lines for the holes. Claude can map one from the aerial photo. You need the Claude app, and it uses your own Claude plan.

1. In the Course builder, find the course and press **Next: check this course**.
2. If it has no holes, step 2 says **No holes on the map**. Press **Map it with Claude**, and allow the game's tools
   when Claude asks. It can take half an hour or more. What it has marked is kept if it stops.
3. Claude looks for the scorecard on the web. If there is none, it asks you for yours. It marks the greens, tees,
   fairways and bunkers it can see, and the game moves each outline onto the mown edge. The card's pars and yardages
   then settle which hole is which.
4. Back in the Course builder, step 2 shows the finished map. Every hole has its length beside the scorecard's, and the
   ones to check are marked. To swap two holes, pick the other number. If an outline is wrong, press **Open Claude**
   and tell it.
5. Press **Next: build from this map**, then **Build this course**. Nothing is built before that.

In the Course builder's Classic view, the same buttons are on the course's card. There you start with **See what's mapped
there** and end with **Build it from this map**.

Trees can hide a tee or the edge of a fairway, and then it is a guess. After the course is built, you can move outlines
in the course editor. Updating the course keeps the map.

## Survey a whole course against photos

Press **Start with Claude** on the course editor's AI assistant tab. It opens the Claude app on a new chat
with the request typed in, and you press Send. If Claude isn't connected to the game yet, the game offers to
do that first. It uses your own Claude plan: the game sends nothing to the AI itself. A whole course uses a
lot of a plan, and a survey that reaches your limit can go on later.

The same button is in the Course builder, in step 4, **Make it better**, for any course you've built. (In its
Classic view, tick **Have Claude compare it with photos** before you build, and the button is there when the
course is ready.)

With another assistant, press **Copy a request to survey it** and paste it there.

The assistant looks for photos of the real course on the web, goes round every hole and the
clubhouse, and lists what differs. Nothing on the course changes until you say so:

* **Waiting for you** has each tree, building, fence, bridge, car park, rock or outline it would change, with the reason, how sure it is
  and the photo it saw it in. Apply or skip them one at a time, all at once, or only the ones it's sure of.
* **Trees** are checked for their kind and height too, as far as the photos show them. Where a tree stands and
  is the wrong kind, the assistant changes it where it stands. The course has to be in the game first. Making a
  tree shorter or taller goes from 0.4 to 2.5 times what it was.
* **Buildings** that are missing are put up, and one that is the wrong kind, size or way round is changed. They are the
  game's own houses, barns, shelters and so on, so they match a real one in outline, size, storeys and style, not in
  every detail. Fences, walls, drives and footbridges go up the same way.
* **Greens, fairways, bunkers, tees and ponds** are drawn again where the aerial photo clearly shows another edge. The
  height and slopes of the ground stay as they are.
* **Car parks** are compared with the aerial photo one by one: a missing one is drawn, one with the wrong shape
  is put right, and one that isn't there is taken out. Once you apply it, press Save: the game then builds the
  course again in the background, with painted bays and parked cars. Gravel and grass car parks get no bays.
* **Cliffs by the sea** are on the same list. The game draws every sea cliff as pale, smooth, bare rock. Your
  assistant can give a course's cliffs the colour of the real ones, break them into ledges, blocks or
  columns, let grass and shrubs grow on them, and put rock or sand at their foot: all of them, or one
  stretch. The height of the cliffs and where they run still come from the survey of the ground. The course
  has to be in the game first; load it again to see them.
* **To model in Blender** has up to 3 buildings, 6 rock formations (a rock in the sea, a reef, a cliff),
  6 other things (a turf fan, a sign, a windmill) and 3 kinds of tree the game hasn't got, dead ones too, that are worth a model of their own, with what it had to guess. Yes puts one on the list to build: see
  [Build what you said yes to](#build-what-you-said-yes-to).
* **Survey against photos** says how far it got, which holes had no photo, and what it can't change itself,
  such as a slope.

## After you've chosen

**What to do now**, at the top of the AI assistant tab, always shows the next step:

1. **Choose what you want.** Apply or Skip what waits.
2. **Save.** What you applied is on the course in the editor, but not in the game yet. Save puts it in.
3. **Wait.** Small changes take a few seconds. Car parks, outlines and trees taken out need the course built again,
   which takes some minutes in the background. You can close the editor or play another course meanwhile.
4. **Play it.** The box says when the changes are in the game. Under **What it changed**, Remove takes one out again.

## The wish list

**Wish list**, below the survey on the same tab, has what the assistant saw and couldn't put on the course. Lists from earlier
surveys have things it can do now, such as fences and bridges. **Do these with Claude** opens the Claude app with the
request typed in. What it can build waits for your yes like everything else, what needs a model is made in Blender,
and it takes off the list what it has done.

A survey cut short goes on where it stopped: ask your assistant to go on with it. A tree on the list is
placed from the aerial photo, which can be a few metres out, so use Show to check it on the map.

## Build what you said yes to

After a survey, **Building in Blender** on the AI assistant tab lists the buildings, rocks, trees and other things you said yes to.

1. Press **Build with Claude**. The game looks for Claude and Blender. If something isn't set up, it says
   what it would change and asks first.
2. Claude needs its own Blender connector, once: in Claude open Plugins (Customize in some versions), then
   Connectors, and install the one by Blender Lab.
3. Open Blender and leave it open. Claude opens with the request typed in, and you press Send.
4. Claude builds one thing at a time from the photos, compares its picture of the model with them, and puts
   it forward. It comes to **Waiting for you** with that picture and what it had to guess.
5. **Apply** puts it on the course, in place of the map's own building if there is one. Load the course again
   to see it. **Skip** leaves it off: tell Claude what to change and it builds it again.

A kind of tree is drawn in place of the nearest one the game has, at each spot the assistant found, and the ball
meets it as that nearest kind. Take the model out of your mods folder and the game's own tree is drawn again.

The models are kept in your mods folder, in a folder with the course's name. A model you have there already is
never written over. Claude works in Blender by running code there, and that code could change or delete your
files: read what it asks to do before you allow it, and save your other Blender work first.

## Things to know

* **The course editor while the assistant works.** It is simplest to close it. An editor that was
  open notices what the assistant did since: it will not save over that, and shows Load it again.
* **Taking changes back.** Take back in the course editor, or ask the assistant to undo or to list
  the change sets. What a course held before each of the last 20 change sets is kept in
  `<course>.sat/mcp/`, with the list of change sets and what is waiting (`changes.json`).
* **Earlier versions.** The course editor's Versions tab lists the assistant's changes beside your own
  saves. Go back to any of them, and what the assistant list shows as kept or taken back follows.
* **Photos from the web** are downloaded to this computer for the assistant to look at, and the
  assistant's app sends what it looks at to its maker. They are not put in the course.
* **A whole course is a lot of pictures.** On a smaller plan the assistant may reach its limit
  partway. The changes made so far are saved; ask it to carry on from the next hole.
* The Unreal game shows the changes once the course is put in the game again: open it in the
  course editor and press Save. The editor says so when the assistant has changed a course since
  it was last put in the game; that Save rebuilds the whole course, which takes some minutes.

For developers: `lib/coursemcp.js` (tools and protocol), `lib/coursesurvey.js` (the survey), `lib/coursemodel.js` (what is built from it), `lib/coursebuild.js` (buildings, fences, bridges and outlines), `lib/coursetrees.js` and `lib/courselots.js` (the trees and car parks it changes), `lib/mapping.js` (a course mapped from its photo), `lib/photoedge.js` (outlines moved onto the edge that shows), `lib/holeorder.js` (the holes put in order by the scorecard), `lib/courselayout.js` (the map as the builder takes it), `mcp-stdio.js`, `test/coursemcp-test.js`.
Protocol revisions 2024-11-05 to 2025-11-25.
