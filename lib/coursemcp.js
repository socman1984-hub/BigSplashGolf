// The courses, offered to an AI assistant the player already has (Claude Code, Claude Desktop,
// Codex...) as a Model Context Protocol server: tools only. The assistant runs on the player's own
// subscription, in its own app; the game never sees a login or a key. It looks at a course (its
// holes, the aerial photo, what is built, photos of the real course) and changes it through tools
// that check each change as the course editor's Save does - it is never handed the course files.
//
// Every edit_course call is a change set: what the course held before is kept beside its imagery
// (<course>.sat/mcp/), so the player can take a set back (undo_changes) - it and every later one.
// Each change of a set is kept too (what, where, why), for the course editors to mark on the map:
// what the assistant did, told apart from what was there. And the player can have the assistant's
// changes wait to be approved (the editors' "Ask me first", or edit_course's mode "suggest"): they
// are checked and kept as pending, and nothing changes until the player approves them.
//
// Two ways in, the same tools:
//   http    POST /mcp on the helper (server.js), from this computer only
//   stdio   node mcp-stdio.js (for apps that start a program rather than call a URL)
// Protocol: MCP revisions 2024-11-05 to 2025-11-25 (initialize, tools/list, tools/call, ping).
// A client speaking a newer one is told which are supported, and falls back.
//
// Course space: x east, z north, metres (lib/builder.js).

import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import net from 'node:net';
import dns from 'node:dns/promises';
import { geoFor } from './imagery.js';
import {
  holeList, builtThings, aerialJpeg, fromPx, toPx, readRefs, refsState, refFile, addPhoto, updatePhoto, findPhotos, refsJob,
  forSending, readAnswer, tallGrassAt, addWishes, wishlistText, clearWishlist, dropWishes,
} from './photoref.js';
import { readSurvey, writeSurvey, surveyGoing, areasOf, areasLeft, areaName, badPhotos, METHOD, GROUNDS, AERIAL, SURE, MAX_BUILDS, MAX_FORMATIONS, MAX_TREE_KINDS, MAX_OBJECTS, FORMATIONS } from './coursesurvey.js';
import { TREE_SPECIES, TREE_MIXES } from '../public/js/treeplace.js';
import { BUILDING_TYPES, REMOVED, buildingKey, buildingTest, footprintInfo } from '../public/js/buildingtypes.js';
import { modModels, openStructures, placedModel, glbWeight, treeModel } from './gamemods.js';
import { openTrees, setTrees, addTreesAt, takeTrees, kindsSaid, isTreeModel } from './coursetrees.js';
import { lotsOf, areaOf, middleOf, crosses, shared, SURFACES } from './courselots.js';
import { builder, alongWater, openBridges, mapStanding, standing, strips, linesSaid, bridgesSaid, fromOutline, footprint, PUT_BUILDINGS, HOUSE_STYLES, LINE_KINDS, BRIDGE_LOOKS, SHAPE_KINDS } from './coursebuild.js';
import { brief, treeBrief, places, stateOf, pictureFile, pictureId, MOST_TRIANGLES, MOST_TREE_TRIANGLES, inSea, SEA_DEEP } from './coursemodel.js';
import { MAP_TOOLS, mapTools } from './mapping.js';
import { loadOsm } from './builder.js';
import { MOW_PATTERNS, GRASS_RANGE, nearestGrass, courseGrass, courseMowing, courseSurface, surfaceData, grassCm } from '../public/js/mowing.js';

export const MCP_VERSIONS = ['2025-11-25', '2025-06-18', '2025-03-26', '2024-11-05'];
const COURSE_EXT = '.course.json';
const VIEW_PX = 784;            // an aerial view's longest side (28 x 28)
const MAX_CHANGES = 200;        // in one edit_course call
const KEEP_SETS = 20;           // change sets a course keeps
const SPECIES = [...TREE_MIXES.filter((m) => m.id !== 'auto'), ...TREE_SPECIES].map((s) => s.id);
const BUILDINGS = BUILDING_TYPES.map((t) => t.id);
const MOWS = MOW_PATTERNS.map((p) => p.id);
const CHANGE_TYPES = ['add_tree', 'add_tree_area', 'remove_trees', 'tall_grass', 'clear_tall_grass', 'set_building', 'set_water', 'add_rocks', 'add_plants', 'place_model', 'remove_model', 'set_cliffs', 'set_trees', 'set_parking', 'put_building', 'put_line', 'put_bridge', 'set_shape'];
const PUTS = ['put_building', 'put_line', 'put_bridge', 'set_shape'];   // (lib/coursebuild.js)
// The rocks' looks (the game's FOTGTreeDesign::RockModels; "game": the course's own stones)
const ROCK_LOOKS = ['game', 'mossy', 'grey', 'river', 'field', 'plains', 'volcanic'];
// What grows in a bed or against a wall (the game's SM_BS_Bed... models, OTGCourseTrees.cpp BuildBeds):
// its size across as it mostly is, and the colour it is where none is said (null: has to be)
const BED_PLANTS = {
  flowers: { said: 'flowers', one: 'a clump of flowers', size: 0.5, color: null, about: 'a low mound covered in bloom (petunias, begonias, impatiens, geraniums), 0.7 as high as it is wide' },
  spikes: { said: 'flower spikes', one: 'a clump of flower spikes', size: 0.6, color: null, about: 'upright spikes of bloom over leaves (salvia, lavender, lupins), as high as wide' },
  grass: { said: 'ornamental grasses', one: 'an ornamental grass', size: 1, color: '#8c9a56', about: 'a fountain of ornamental grass, as high as wide' },
  shrub: { said: 'shrubs', one: 'a shrub', size: 1, color: '#3d5a28', about: 'a dense round shrub (box, juniper, barberry), colors are its leaves\'' },
  blossom: { said: 'flowering shrubs', one: 'a flowering shrub', size: 1.2, color: null, about: 'the same shrub in flower (azalea, rhododendron, hydrangea, roses)' },
};
const MAX_PLANTS = 600;         // plants one add_plants change may set
const MAX_ROCKS = 600;          // rocks one add_rocks change may lay
// (the parts of a course a change set can touch, and so what is kept of it beforehand)
// The sea cliffs' look (the game's structures.json "coast", drawn by OTGCoast.cpp)
const CLIFF_FACES = ['smooth', 'layered', 'blocky', 'columns'], MAX_CLIFFS = 12;
const REAL_KEYS = ['userTrees', 'treeAreas', 'removedTrees', 'tallGrass', 'buildingTypes', 'rocks', 'beds'];
const COURSE_KEYS = ['DefaultStimp', 'Mowing', 'Grass', 'Surface', 'TreesOff'];

const fin = Number.isFinite, r1 = (v) => Math.round(v * 10) / 10, r2 = (v) => Math.round(v * 100) / 100, r4 = (v) => Math.round(v * 1e4) / 1e4;
const clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));
const pointInPoly = (poly, x, z) => {
  let inside = false;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const [xi, zi] = poly[i], [xj, zj] = poly[j];
    if (zi > z !== zj > z && x < ((xj - xi) * (z - zi)) / (zj - zi) + xi) inside = !inside;
  }
  return inside;
};
// (said at the end of every piece of work: a player who has approved things has to know what comes next)
const NEXT = 'When you finish, tell the player what to do next, in these steps: 1. In the course editor, AI assistant tab, look through "Waiting for you" and press Apply on what they want. 2. Press Save: that puts it in the game. Some changes rebuild the course, a few minutes, and the tab shows how far it is. 3. When the tab says it is ready, play the course. Anything they don\'t like can be taken out again under "What it changed".';
class Wrong extends Error {}    // (something the assistant can put right: told as the tool's result)

const INSTRUCTIONS = `Big Splash Golf is a golf simulator whose courses are built from maps and aerial photos of real courses. These tools let you make a built course look more like the real one.

Positions are in course space: x east, z north, in metres. view_course_area returns a north-up picture and the rule for turning a pixel on it into x and z; a change can give either x and z, or px and py on a view you were shown (pass that view's id as "view").

A good way to work: get_course first. Then, a hole at a time, view_course_area (layer "built" shows the trees and buildings the simulator already has, so you don't add what is there), look at photos of the real hole (list_reference_photos, view_reference_photo; find_reference_photos or add_reference_photo bring more in), and make the changes with edit_course. Only change what a photo or another good source shows; leave the rest. Give each edit_course call a note saying what it was based on.

The player's own 3D models (their mods: get_course lists them) can be put up with place_model and taken down with remove_model. Those go straight into the game's copy of the course: it only has to be loaded again. Before you build a model or put one up, call mark_spot with where you think it goes and ask the player to check it: the game shows them a little map with its outline and front, where they can say it's right or move it. Wait for their word, then read their answer in get_course (spots) and use that place.

A course with no holes on the map at all is mapped from its aerial photo instead, before it is built: when the player asks for that, start with map_course.

To compare a whole course with photos of the real one, start with survey_course: it says how, keeps your place from one hole to the next, and holds everything you find for the player to approve. For one thing the player names, just do that. What they said yes to having modelled in Blender comes from model_next, one at a time, and goes back with offer_model.

What you can change with edit_course: trees (single ones, stands, the kind and height of those that stand already, trees taken out), tall grass, rocks, boulder walls, flower beds and shrubs, car parks, buildings (new ones put up; any that stands there changed, resized, turned, moved or taken out), fences, stone walls, roads, footbridges, the walls round a pond, the outlines of greens, fairways, bunkers, tees and ponds, whether water is a pond or a stream, the sea cliffs, and the course's look (green speed, rough and tall-grass height, mowing patterns, game or aerial-photo colours, tree species turned off). Anything else that stands on a course (a turf fan, a sign, a statue, a windmill, a dead tree) can be modelled in Blender: suggest_models or a survey puts it forward. So never tell the player that something can't be added before you have looked for the change that does it. Only what none of these can do, above all the height and slopes of the ground, goes to log_cannot_build: the player sees that list on the course editor's AI assistant tab.

Every edit_course call can be taken back with undo_changes, and the course editor marks what you changed on its map. If the player has asked to approve changes first, edit_course says so: the changes then wait in the course editor and nothing has changed yet, so say that rather than that it is done. ${NEXT}`;

// ------------------------------------------------------------------ the tools, as the client is told them

const course = { type: 'string', description: 'The course id, from list_courses' };
const obj = (properties, required = []) => ({ type: 'object', properties, required, additionalProperties: false });
const images = { 'anthropic/maxResultSizeChars': 500000 };
// What can be modelled in Blender (record_survey and suggest_models)
const MODELS = {
  buildings: { type: 'array', maxItems: MAX_BUILDS, items: obj({
    what: { type: 'string', description: 'What it is, in a few words the player will recognise' }, x: { type: 'number' }, z: { type: 'number' },
    width_m: { type: 'number', description: 'Across its front' }, depth_m: { type: 'number' }, facing_deg: { type: 'number', description: 'Which way its front looks, clockwise from north' },
    why: { type: 'string', description: 'What the photos show against what the simulator has' }, guessed: { type: 'string', description: 'The sides or parts no photo shows' },
    photos: { type: 'array', items: { type: 'string' } }, sure: { type: 'string', enum: SURE },
  }, ['what', 'x', 'z', 'width_m', 'depth_m', 'facing_deg', 'why', 'photos']), description: 'Buildings worth modelling in Blender, for the player to say yes or no to. Nothing is built by this' },
  formations: { type: 'array', maxItems: MAX_FORMATIONS, items: obj({
    what: { type: 'string', description: 'What it is, in a few words the player will recognise' },
    rock: { type: 'string', enum: Object.keys(FORMATIONS), description: Object.entries(FORMATIONS).map(([k, v]) => `${k}: ${v}`).join('; ') },
    x: { type: 'number' }, z: { type: 'number' }, width_m: { type: 'number' }, depth_m: { type: 'number' },
    height_m: { type: 'number', description: 'Above the water, or above the ground at its foot' },
    facing_deg: { type: 'number', description: 'Which way its width_m side looks, clockwise from north (0 when it makes no odds)' },
    also_at: { type: 'array', maxItems: 20, items: { type: 'array', items: { type: 'number' } }, description: 'Other places the same model would do, turned and resized: [[x, z], ...]' },
    why: { type: 'string', description: 'What the photos show against what the simulator has: colour, blocks, beds, columns' }, guessed: { type: 'string', description: 'The sides no photo shows' },
    photos: { type: 'array', items: { type: 'string' } }, sure: { type: 'string', enum: SURE },
  }, ['what', 'rock', 'x', 'z', 'width_m', 'depth_m', 'height_m', 'why', 'photos']), description: 'Rock formations too big for add_rocks (over 4 m), to model in Blender: the player says yes or no to each. Nothing is built by this' },
  new_trees: { type: 'array', maxItems: MAX_TREE_KINDS, items: obj({
    what: { type: 'string', description: 'The tree\'s common name ("Italian stone pine")' },
    like: { type: 'string', enum: TREE_SPECIES.map((s) => s.id), description: 'The nearest the simulator has: what it counts as for the ball, and is drawn as where the model is missing' },
    height_m: { type: 'number', description: 'A grown one here' }, crown_m: { type: 'number', description: 'Its crown\'s width' },
    all_of: { type: 'string', enum: TREE_SPECIES.map((s) => s.id), description: 'When every tree the simulator has of one kind is really this' },
    where: { type: 'array', maxItems: 20, items: obj({ x: { type: 'number' }, z: { type: 'number' }, radius_m: { type: 'number' }, from: { type: 'array', items: { type: 'string' } }, height_m: { type: 'number' } }, ['x', 'z', 'radius_m']), description: 'Otherwise: circles whose trees (only those of the kinds in "from", when given) are really this; height_m where theirs is wrong too' },
    add_at: { type: 'array', maxItems: 60, items: { type: 'array', items: { type: 'number' } }, description: 'Spots where one stands on the aerial photo and the simulator has none' },
    why: { type: 'string', description: 'How the photos show it is this tree: crown, trunk, bark, leaves. And why none the simulator has would do' }, guessed: { type: 'string' },
    photos: { type: 'array', items: { type: 'string' } }, sure: { type: 'string', enum: SURE },
  }, ['what', 'like', 'height_m', 'crown_m', 'why', 'photos']), description: 'Kinds of tree the simulator hasn\'t got, to model in Blender and draw in place of the nearest one. Only ones a golfer would notice. The player says yes or no to each' },
  objects: { type: 'array', maxItems: MAX_OBJECTS, items: obj({
    what: { type: 'string', description: 'What it is, in a few words the player will recognise' },
    places: { type: 'array', minItems: 1, maxItems: 40, items: obj({ x: { type: 'number' }, z: { type: 'number' }, facing_deg: { type: 'number' } }, ['x', 'z']), description: 'Each place one stands, and which way its front looks there, clockwise from north' },
    width_m: { type: 'number', description: 'Across its front' }, depth_m: { type: 'number' }, height_m: { type: 'number' },
    why: { type: 'string', description: 'What the photos show' }, guessed: { type: 'string', description: 'The sides or parts no photo shows' },
    photos: { type: 'array', items: { type: 'string' } }, sure: { type: 'string', enum: SURE },
  }, ['what', 'places', 'width_m', 'depth_m', 'height_m', 'why', 'photos']), description: 'Anything else that stands on the course and the game has no version of (a turf fan, a sign, a statue, a windmill), to model in Blender once and stand in each place' },
};
const TOOLS = [
  { name: 'list_courses', title: 'List courses', read: true, description: 'The courses on this computer: id, name, location, holes.', inputSchema: obj({}) },
  { name: 'get_course', title: 'Read a course', read: true, description: 'A course in full: where it is, its extent in metres, each hole (tee, green, par, length), its look (green speed, grass heights, mowing, colours), the buildings and water with their positions, how many trees it has, its change sets, and the ids of the tree species and building types the game has.', inputSchema: obj({ course }, ['course']) },
  {
    name: 'view_course_area', title: 'Look at part of a course', read: true, _meta: images,
    description: 'A north-up picture of part of the course, with its scale and the rule for turning a pixel into x and z. layer "aerial" is the aerial photo of the real course; "built" is the same dimmed with the trees (green circles), buildings (orange) and car parks (blue) the simulator has, and its tall grass (yellow); "both" returns the two. Give a hole number, or a centre (x, z) with size_m, or neither for the whole course.',
    inputSchema: obj({ course, hole: { type: 'integer', minimum: 1 }, x: { type: 'number' }, z: { type: 'number' }, size_m: { type: 'number', minimum: 60, maximum: 3000, description: 'The width and height of the ground shown, with x and z (default 300)' }, layer: { type: 'string', enum: ['aerial', 'built', 'both'] } }, ['course']),
  },
  { name: 'list_reference_photos', title: 'List photos of the real course', read: true, description: 'The photos of the real course kept for it: id, caption, hole, where each was taken if known, and where it came from. Also whether a search is running.', inputSchema: obj({ course }, ['course']) },
  { name: 'view_reference_photo', title: 'Look at a photo of the real course', read: true, _meta: images, description: 'One of the course\'s reference photos, with what is known about it.', inputSchema: obj({ course, photo: { type: 'string', description: 'The photo id' } }, ['course', 'photo']) },
  { name: 'find_reference_photos', title: 'Find photos on the web', open: true, description: 'Looks for photos of the real course: freely licensed Wikimedia Commons pictures taken inside it, and the pictures on the course\'s own website. They are kept on this computer for you to look at. Takes up to two minutes.', inputSchema: obj({ course }, ['course']) },
  { name: 'add_reference_photo', title: 'Add a photo from a web address', open: true, description: 'Downloads a picture (JPEG or PNG) you found on the web and keeps it as a reference photo of the course. Say what it shows, the hole if you know it, and the page you found it on.', inputSchema: obj({ course, url: { type: 'string', description: 'The picture\'s own https address' }, caption: { type: 'string' }, hole: { type: 'integer', minimum: 1 }, page: { type: 'string', description: 'The web page the picture is on' }, credit: { type: 'string' } }, ['course', 'url']) },
  { name: 'place_reference_photo', title: 'Say where a photo was taken', description: 'Sets where on the course a reference photo was taken, which way the camera faced (degrees clockwise from north) and its hole, once you have worked them out.', inputSchema: obj({ course, photo: { type: 'string' }, x: { type: 'number' }, z: { type: 'number' }, heading: { type: 'number' }, hole: { type: 'integer', minimum: 1 } }, ['course', 'photo']) },
  {
    name: 'edit_course', title: 'Change a course', destructive: true,
    description: `Changes the course: up to ${MAX_CHANGES} placed changes and the course's look, as one change set that undo_changes can take back. Each change is checked; one that would change nothing (a tree where one stands, off the course, on a building) is left out and said. Placed changes take x and z in metres, or px and py on the view named by "view".\n`
      + 'add_tree: size small (8 m), medium (13 m) or large (20 m), species. add_tree_area: a circle (radius_m 5-80) or a polygon (points), density, species, height_min_m and height_max_m. remove_trees: radius_m 2-60. tall_grass and clear_tall_grass: radius_m 2-50. set_building: building is a type id, or "removed". set_water: water is "pond" (lies flat) or "stream" (runs downhill), banks true to cut banks for a stream. '
      + `add_rocks: rocks "single" (one boulder at x, z), "pile" (count stones, 2-${MAX_ROCKS}, within radius_m 1-20 of x, z: rip-rap, a rock garden) or "line" (stones side by side along points [[x, z], ...], rows 1-3 deep: a rock edge on a bank. Along water it is moved onto the water\'s edge, and along a pond it becomes the game\'s stone wall there); rock_size_m 0.3-4 across (about 0.6 for wall stones, 1-2 for boulders); rock_look one of ${ROCK_LOOKS.join(', ')}. With height_m (0.5-4) the line is a wall of boulders stacked that high: points run along its foot, and facing_deg (needed) is which way its face looks, clockwise from north, away from the bank it holds. Its stones lean back on the bank behind it, bigger ones at the bottom.\n`
      + `add_plants: planting that is part of a landscaped feature. plant is one of ${Object.entries(BED_PLANTS).map(([k, v]) => `${k} (${v.about})`).join('; ')}. plants_as "bed" fills an outline (points, 3 or more) or a circle (x, z, radius_m 0.5-20), "row" runs along points, rows 1-4 deep, "single" is one at x, z. colors: 1 to 5 "#rrggbb" as the photo shows them in daylight, leaving out its shadows; color_mix is "mixed" (plant by plant), "drifts" (patches of each) or "rows" (a color to each row). plant_size_m 0.25-3 across. Plants touch unless spacing_m says how far apart. Ones that would stand in a building or a rock are left out, so lay the rocks first. One change is one kind of plant: a bed of three kinds is three changes.\n`
      + 'place_model: one of the player\'s own 3D models put up with its middle at x, z: model is its id from get_course, facing_deg which way its front looks (clockwise from north, 0 north), size_percent 10-400 (100: as it was made), replace_building true to take out the map\'s own building where it stands. remove_model: takes down what was put up nearest x, z (within 15 m; a model id narrows it). Both need the course to be in the game.\n'
      + 'set_cliffs: how the rock where the land meets the sea looks. x, z is a spot on those cliffs; radius_m (20-3000) is the stretch round it, or whole_coast true for all of them (a stretch is laid over it, and blends at its edges). rock_color is the rock as a photo shows it in full sun, "#rrggbb" (not its shadows, not wet rock: the game darkens the foot itself). face: smooth (as the game has it), layered (beds, ledges), blocky (broken blocks) or columns (upright ribs); broken 0-1 is how rough. plants 0-1: how much grass and brush grows on the slope (0 bare, 0.3 patches, 0.7 mostly green). foot: "rock" or "sand" at the waterline. What is left out is as the game has it: pale sand-coloured rock (about #d8bf98), smooth, bare, sand at the foot. It needs the course to be in the game, and a sea.\n'
      + 'set_trees: trees that stand already made right where they stand. Which: a circle (x, z, radius_m 1-300), a polygon (points) or whole_course true, and "from" (species ids) for only those kinds. What: species (one species, not a mix), height_m (their average: each stays taller or shorter than the rest as it was), model (a tree model\'s id, or "auto" for the game\'s own). Use it in place of remove_trees and add_tree when a tree is there and its kind or height is wrong. With add_at [[x, z], ...] in place of a circle it plants new ones there: species and height_m (a fairway is fine, as for a lone tree in the middle of one; not a green, tee, bunker or water). Needs the course to be in the game.\n'
      + 'set_parking: a car park. points is its outline on the ground, 3 to 80 corners in order, from the aerial photo. x, z inside one that is there reshapes or moves that one; without x, z it is a new one. remove true (with x, z) takes one out. surface: asphalt, concrete, gravel or grass (the last two get no painted bays). The game lays out the bays and parks the cars.\n'
      + `put_building: a building of the game's own. New: building (${PUT_BUILDINGS.join(', ')}), with x, z (its middle), width_m (across the front), depth_m and facing_deg (which way the front looks, clockwise from north), or with points, its outline from the aerial photo, for an L or any odd shape. storeys 1-3 (commercial to 6), style for a house (${HOUSE_STYLES.join(', ')}). With x, z ON a building that stands there, the map's or one put up, it changes that one instead: give only what differs (building, width_m, depth_m, facing_deg, storeys, style, points), or to [x, z] to move it, or remove true. Models put up can be moved, turned, resized (width_m) and removed the same way.\n`
      + `put_line: line is one of ${LINE_KINDS.join(', ')}; points [[x, z], ...] is where it runs (2-60). A wooden fence is posts and rails 1.2 m high, a stone wall 0.95 m. The pond walls hold up a bank at the water: give the two ends, at the edge of one pond, and it follows the edge the shorter way (points between say which way). The game already walls the edge where a green, tee or fairway comes right up to a pond, and round an island green. width_m for a road. With x, z by one put up it changes that one; remove true takes it out.\n`
      + `put_bridge: a footbridge from_end [x, z] to_end [x, z], both on the bank, not in the water. look ${BRIDGE_LOOKS.join(', ')} (japanese: a stone arch), arch and rails true or false, width_m 1.2-6. With x, z on a bridge it changes that one; remove true takes it out, the map's too. A bridge put where another stands takes its place: the old one goes.\n`
      + `set_shape: the outline of a ${SHAPE_KINDS.join(', ')} (shape) drawn again or added: points, 3-200 corners in order, from the aerial photo. x, z on one that is there draws that one again (a green must keep holding its pins) or, with remove true, takes it out. Draw a smooth edge with a corner every 2-4 m. The height of the ground can't be changed.`,
    inputSchema: obj({
      course,
      note: { type: 'string', description: 'What these changes are and what they were based on (shown to the player)' },
      mode: { type: 'string', enum: ['apply', 'suggest'], description: '"suggest" leaves the changes for the player to approve one by one in the course editor instead of making them. The player can also require that, whatever is asked here.' },
      view: { type: 'string', description: 'The id of the view that px and py are on' },
      changes: { type: 'array', maxItems: MAX_CHANGES, items: { type: 'object', required: ['type'], properties: {
        type: { type: 'string', enum: CHANGE_TYPES },
        x: { type: 'number' }, z: { type: 'number' }, px: { type: 'number' }, py: { type: 'number' },
        size: { type: 'string', enum: ['small', 'medium', 'large'] },
        species: { type: 'string', enum: SPECIES },
        radius_m: { type: 'number' },
        points: { type: 'array', description: 'A tree area\'s or car park\'s outline (3 to 80 points), a line of rocks or foot of a boulder wall (2 to 40), a bed of plants or a row of them, a building\'s outline, a fence or road, or a shape\'s outline: [[x, z], ...] in metres', items: { type: 'array', items: { type: 'number' } } },
        density: { type: 'string', enum: ['sparse', 'medium', 'dense'] },
        height_min_m: { type: 'number' }, height_max_m: { type: 'number' },
        building: { type: 'string', enum: [...new Set([...BUILDINGS, ...PUT_BUILDINGS, REMOVED])] },
        water: { type: 'string', enum: ['pond', 'stream'] }, banks: { type: 'boolean' },
        rocks: { type: 'string', enum: ['single', 'pile', 'line'] }, count: { type: 'integer' }, rows: { type: 'integer' },
        plant: { type: 'string', enum: Object.keys(BED_PLANTS) }, plants_as: { type: 'string', enum: ['single', 'row', 'bed'] }, colors: { type: 'array', maxItems: 5, items: { type: 'string' } }, color_mix: { type: 'string', enum: ['mixed', 'drifts', 'rows'] }, plant_size_m: { type: 'number' }, spacing_m: { type: 'number' },
        rock_size_m: { type: 'number' }, rock_look: { type: 'string', enum: ROCK_LOOKS },
        model: { type: 'string', description: 'A model\'s id, from get_course' }, facing_deg: { type: 'number' }, size_percent: { type: 'number' }, replace_building: { type: 'boolean' },
        whole_coast: { type: 'boolean' }, rock_color: { type: 'string', description: '"#rrggbb"' }, from: { type: 'array', items: { type: 'string', enum: TREE_SPECIES.map((s) => s.id) } }, whole_course: { type: 'boolean' }, height_m: { type: 'number' }, add_at: { type: 'array', maxItems: 60, items: { type: 'array', items: { type: 'number' } } }, surface: { type: 'string', enum: SURFACES }, storeys: { type: 'integer' }, style: { type: 'string', enum: HOUSE_STYLES }, width_m: { type: 'number' }, depth_m: { type: 'number' }, to: { type: 'array', items: { type: 'number' }, description: 'put_building: where its middle moves to, [x, z]' }, line: { type: 'string', enum: LINE_KINDS }, from_end: { type: 'array', items: { type: 'number' } }, to_end: { type: 'array', items: { type: 'number' } }, look: { type: 'string', enum: BRIDGE_LOOKS }, arch: { type: 'boolean' }, rails: { type: 'boolean' }, shape: { type: 'string', enum: SHAPE_KINDS }, remove: { type: 'boolean' }, face: { type: 'string', enum: CLIFF_FACES }, broken: { type: 'number' }, plants: { type: 'number' }, foot: { type: 'string', enum: ['rock', 'sand'] },
        why: { type: 'string' },
        photos: { type: 'array', items: { type: 'string' }, description: `The reference photos that show it (their ids), or "${AERIAL}" for the aerial photo: the player sees them beside the change` },
        sure: { type: 'string', enum: SURE, description: 'How sure you are of it' },
      } } },
      look: obj({
        green_speed: { type: 'number', description: 'Stimp, 6 to 15' },
        rough_height_cm: { type: 'number', description: `${grassCm('rough', GRASS_RANGE.rough.min)} to ${grassCm('rough', GRASS_RANGE.rough.max)}` },
        tall_grass_height_cm: { type: 'number', description: `${grassCm('native', GRASS_RANGE.native.min)} to ${grassCm('native', GRASS_RANGE.native.max)}` },
        fairway_mowing: { type: 'string', enum: MOWS }, green_mowing: { type: 'string', enum: MOWS },
        fairway_colours: { type: 'string', enum: ['game', 'photo'] }, green_colours: { type: 'string', enum: ['game', 'photo'] }, rough_colours: { type: 'string', enum: ['game', 'photo'] },
        trees_off: { type: 'array', items: { type: 'string', enum: TREE_SPECIES.map((s) => s.id) }, description: 'Species that don\'t grow on this course: the game grows others in their place. The whole list.' },
      }),
    }, ['course', 'note']),
  },
  {
    name: 'mark_spot', title: 'Show the player where something will go',
    description: 'Marks where you think something goes, before it is built or put up: the game shows the player a little aerial map with its outline and an arrow for its front, and they say it is right or move it. Nothing on the course changes. Marking the same thing again (the same "what") moves its mark. Give x and z of its middle, or px and py on a view; its width across the front and its depth; and which way its front faces. Then ask the player to look, wait, and read their answer in get_course (spots).',
    inputSchema: obj({
      course, what: { type: 'string', description: 'What goes there, in a few words the player will recognise' },
      x: { type: 'number' }, z: { type: 'number' }, px: { type: 'number' }, py: { type: 'number' }, view: { type: 'string', description: 'The id of the view that px and py are on' },
      width_m: { type: 'number' }, depth_m: { type: 'number' }, facing_deg: { type: 'number', description: 'Which way its front looks, clockwise from north (0 north)' },
      why: { type: 'string', description: 'What tells you it goes there (shown to the player)' },
    }, ['course', 'what', 'width_m', 'depth_m', 'facing_deg']),
  },
  {
    name: 'survey_course', title: 'Survey a course against photos',
    description: 'Starts a survey of a course against photos of the real one, or goes on with the one under way: returns how to do it, the areas done and left, and what to look at next. While a survey is under way nothing on the course changes: every edit_course call waits for the player. do "stop" ends it early (what was found stays waiting), "restart" begins again.',
    inputSchema: obj({ course, do: { type: 'string', enum: ['go', 'stop', 'restart'] }, buildings: { type: 'boolean', description: 'Whether to look for buildings to model in Blender too (default true); set when a survey starts' } }, ['course']),
  },
  {
    name: 'record_survey', title: 'Finish one area of a survey',
    description: 'Records that an area of the survey is done, with what was found there that edit_course doesn\'t hold, and how its trees (for the grounds its car parks too) compare. Once for each hole and once for the grounds, also where nothing differed or no photo shows it.',
    inputSchema: obj({
      course, hole: { type: 'integer', minimum: 1, description: 'The hole done; leave out for the grounds' },
      summary: { type: 'string', description: 'What was compared and found, in a sentence or two (shown to the player)' },
      trees_compared: { type: 'string', description: 'The trees here, photo against simulator: the kinds and rough heights the photos show, the kinds and heights the simulator has (view_course_area says), and what you put right. Say so when no photo shows them well enough' },
      car_parks_compared: { type: 'string', description: 'For the grounds: each car park on the aerial photo against the simulator\'s (blue): right, missing, the wrong shape or place, or not there, and what you put right' },
      photos: { type: 'array', items: { type: 'string' }, description: 'The photos of this area that were of use' },
      unusable: { type: 'array', maxItems: 40, items: obj({ photo: { type: 'string' }, why: { type: 'string' } }, ['photo', 'why']), description: 'Photos to set aside: another course, too old, a rendering' },
      report_only: { type: 'array', maxItems: 20, items: obj({ text: { type: 'string' }, photos: { type: 'array', items: { type: 'string' } } }, ['text', 'photos']), description: 'What differs that these tools can\'t change (the height or slope of the ground), or that the photos don\'t show well enough to place, such as where a fence runs: then say what you need to know, and ask the player to draw it in the course editor or tell you where it goes' },
      ...MODELS,
    }, ['course', 'summary', 'trees_compared']),
  },
  {
    name: 'suggest_models', title: 'Put things forward to model in Blender',
    description: 'The same buildings, formations, new_trees and objects as record_survey takes, without a survey: for the wish list, and for anything the player asks for. They then wait for the player to say yes to having them modelled. When the player asked for these very things, set player_asked: they go straight on the list and model_next hands them over. Nothing stands on the course until the player has seen the finished model and approved it.',
    inputSchema: obj({ course, player_asked: { type: 'boolean', description: 'The player asked for these in this conversation, or asked for everything on the wish list' }, ...MODELS }, ['course']),
  },
  { name: 'list_changes', title: 'List change sets', read: true, description: 'The change sets made to a course through these tools, newest first, each with its changes, and the changes still waiting for the player to approve.', inputSchema: obj({ course }, ['course']) },
  { name: 'undo_changes', title: 'Take a change set back', destructive: true, description: 'Puts the course back as it was before a change set - which also takes back every change set made after it. Without an id: the latest one.', inputSchema: obj({ course, id: { type: 'string' } }, ['course']) },
  {
    name: 'model_next', title: 'The next thing to model in Blender',
    description: 'The next building, rock formation or kind of tree the player said yes to having modelled (from a survey), with its size, place, photos, how to build it and where to save it. Only needed when the player asks for those to be built. An id gives that one again, to change a model already made; do "drop" takes one the player no longer wants off the list.',
    inputSchema: obj({ course, id: { type: 'string', description: 'One of them, when the player asks for it' }, do: { type: 'string', enum: ['take', 'drop'] } }, ['course']),
  },
  {
    name: 'offer_model', title: 'Put a finished model forward', _meta: images,
    description: 'For what model_next gave you, once it is exported and rendered. do "check" measures the model and shows your render beside the photos; nothing is put forward. do "offer" puts it in front of the player with that picture, to approve in the course editor. Nothing stands on the course until they do.',
    inputSchema: obj({
      course, id: { type: 'string', description: 'The id model_next gave' }, do: { type: 'string', enum: ['check', 'offer'] },
      outline: { type: 'array', maxItems: 60, items: { type: 'array', items: { type: 'number' } }, description: 'For a building: the walls that stand on the ground, seen from above, as [[x, y], ...] in the model\'s own metres (its middle at 0, 0, its front at -y), without canopies, porches on posts and eaves. The game\'s foundation goes under this alone' },
      guessed: { type: 'string', description: 'The sides and parts no photo shows, in a few words (shown to the player)' },
      places: { type: 'array', maxItems: 21, items: obj({ x: { type: 'number' }, z: { type: 'number' }, facing_deg: { type: 'number' }, size_percent: { type: 'number' } }, ['x', 'z']), description: 'Where it stands, when a better look moved it a little or a rock should be turned or resized: each within 15 m of a place the player agreed to. Left out: the places agreed to' },
    }, ['course', 'id', 'do']),
  },
  { name: 'log_cannot_build', title: 'Record what the game can\'t build', description: 'Records things a photo of the real course shows that the game has no way to build, for the developers. One entry per kind of thing, not per sighting.', inputSchema: obj({ course, items: { type: 'array', maxItems: 40, items: obj({ what: { type: 'string' }, where: { type: 'string', description: 'Where on the course' }, why: { type: 'string', description: 'What the game is missing' }, photo: { type: 'string', description: 'The reference photo that shows it' } }, ['what']) } }, ['course', 'items']) },
  { name: 'tick_wishes', title: 'Take things off the wish list', description: 'Takes things off the wish list, or off what the survey left for the player, once you have built them or put them forward. Each by its words as get_wish_list gives them.', inputSchema: obj({ course, done: { type: 'array', maxItems: 60, items: { type: 'string' } } }, ['course', 'done']) },
  { name: 'get_wish_list', title: 'Read the wish list', read: true, description: 'What has been recorded that the game can\'t build, written out for the player to paste into the Big Splash Golf Discord, and what the survey left for the player to put right. An older entry may be something you can build now. The player also has it on the course editor\'s AI assistant tab, with Copy for Discord.', inputSchema: obj({ course }, ['course']) },
];
const GAME_TOOLS = [
  { name: 'put_course_in_game', title: 'Put the course in the game', description: 'Starts writing the course out for the Unreal game, with the changes made so far (the web game shows them without this). Takes several minutes; game_export_status says how it is going.', inputSchema: obj({ course }, ['course']) },
  { name: 'game_export_status', title: 'How the export is going', read: true, description: 'Whether a course is being written out for the Unreal game, and how far along it is.', inputSchema: obj({}) },
];

// ------------------------------------------------------------------ pictures and views

const extentOf = (grid) => ({ minX: grid.minX, minZ: grid.minZ, maxX: grid.minX + (grid.nx - 1) * grid.cell, maxZ: grid.minZ + (grid.nz - 1) * grid.cell });
const image = (buf, mimeType = 'image/jpeg') => ({ type: 'image', data: Buffer.from(buf).toString('base64'), mimeType });
const viewId = (a) => [a.minX, a.minZ, a.maxX, a.maxZ, a.w, a.h].join(',');
export function viewFromId(id) {
  const v = String(id || '').split(',').map(Number);
  if (v.length !== 6 || !v.every(fin) || v[2] <= v[0] || v[3] <= v[1] || v[4] < 1 || v[5] < 1) return null;
  return { minX: v[0], minZ: v[1], maxX: v[2], maxZ: v[3], w: v[4], h: v[5] };
}
// The ground a view shows: a hole with room round it, a square round a point, or the whole course
export function viewArea(c, { hole, x, z, size_m: size }) {
  const e = extentOf(c.grid);
  let box;
  if (Number.isInteger(hole)) {
    const h = c.holes.find((q) => q.number === hole);
    if (!h) throw new Wrong(`This course has no hole ${hole}`);
    const cx = (h.tee.x + h.green.x) / 2, cz = (h.tee.z + h.green.z) / 2;
    const half = Math.max(120, Math.max(Math.abs(h.tee.x - h.green.x), Math.abs(h.tee.z - h.green.z)) / 2 + 70);
    box = { minX: cx - half, maxX: cx + half, minZ: cz - half, maxZ: cz + half };
  } else if (fin(x) && fin(z)) {
    const half = clamp(fin(size) ? size : 300, 60, 3000) / 2;
    box = { minX: x - half, maxX: x + half, minZ: z - half, maxZ: z + half };
  } else box = { ...e };
  for (const k of Object.keys(box)) box[k] = Math.round(box[k]);
  if (box.maxX < e.minX || box.minX > e.maxX || box.maxZ < e.minZ || box.minZ > e.maxZ) throw new Wrong('That is off the course');
  const wM = box.maxX - box.minX, hM = box.maxZ - box.minZ, s = VIEW_PX / Math.max(wM, hM);
  return { ...box, w: Math.max(28, Math.round(wM * s)), h: Math.max(28, Math.round(hM * s)) };
}

// ------------------------------------------------------------------ a course, opened

export function createCourseMcp({ coursesDir, version = '', exportToGame = null, exportState = null, aerial = aerialJpeg, download = null, load = loadOsm, fetchPhoto = undefined, history = null, gameDir = null, modsDir = gameDir && path.join(path.dirname(gameDir), 'Mods'), log = () => {} }) {
  const fileOf = (id) => {
    if (!/^[\w-]+$/.test(id || '')) return null;
    const f = path.join(coursesDir, id, id + COURSE_EXT);
    return fs.existsSync(f) ? f : null;
  };
  const readJson = (f) => JSON.parse(fs.readFileSync(f, 'utf8').replace(/^\uFEFF/, ''));
  function open(id) {
    const file = fileOf(String(id || ''));
    if (!file) throw new Wrong(`No course called "${id}": list_courses gives the ids`);
    const rf = file.slice(0, -COURSE_EXT.length) + '.real.json';
    if (!fs.existsSync(rf)) throw new Wrong('This course has no real-world data, so it can\'t be looked at or changed here');
    const data = readJson(file), real = readJson(rf), geo = geoFor(data, real);
    if (!geo || !real.grid) throw new Wrong('This course has no real-world data, so it can\'t be looked at or changed here');
    const sat = file.slice(0, -COURSE_EXT.length) + '.sat', holes = holeList(data);
    return {
      id, file, rf, sat, data, real, geo, grid: real.grid, holes,
      info: { name: data.CourseName || id, location: data.Location || '', lat: +data.CourseLat, lon: +data.CourseLong, osmType: data.GolfSimBuilder?.osmType, osmId: data.GolfSimBuilder?.osmId },
      ctx: { geo, grid: real.grid, holes },
      built() { return (this.things ||= builtThings(sat, real, holes)); },
      // (what's put up on it in the game: null where it isn't in the game)
      woods() { return this.wood === undefined ? (this.wood = openTrees(gameDir, id)) : this.wood; },
      spans() { return this.span === undefined ? (this.span = openBridges(gameDir, id)) : this.span; },
      structures() { return this.put === undefined ? (this.put = openStructures(gameDir, id)) : this.put; },
    };
  }
  const waters = (c) => (c.real.features?.water || []).map((w, i) => ({ w, i })).filter(({ w }) => !w.hole && w.pts?.length >= 3);

  // ---------------------------------------------------------------- change sets

  const setsDir = (c) => path.join(c.sat, 'mcp');
  // The course's store: { approve, sets: [{ id, at, by, note, made, skipped, changes, look, undone? }],
  // pending: [{ id, at, by, note, text, why, x, z, r, change | look }] } (newest set first)
  const readStore = (c) => {
    let s = null;
    try { s = JSON.parse(fs.readFileSync(path.join(setsDir(c), 'changes.json'), 'utf8')); } catch { /* none yet */ }
    if (Array.isArray(s)) s = { sets: s };
    return { approve: false, sets: [], pending: [], ...(s || {}) };
  };
  const writeStore = (c, st) => { fs.mkdirSync(setsDir(c), { recursive: true }); fs.writeFileSync(path.join(setsDir(c), 'changes.json'), JSON.stringify(st, null, 1)); };
  const tidy = (t, n) => String(t || '').replace(/\s+/g, ' ').trim().slice(0, n);
  // Where a change is, for marking it on a map: { x, z, r } or { x, z, pts } (null: nowhere said)
  function whereOf(ch, view) {
    if (PUTS.includes(ch?.type)) {
      const pts = [...(Array.isArray(ch.points) ? ch.points : []), ...[ch.from_end, ch.to_end, ch.to].filter(Array.isArray)].filter((p) => fin(p?.[0]) && fin(p?.[1]));
      const p = pointOf(ch, view), all = pts.length ? pts : p ? [[p.x, p.z]] : [];
      if (!all.length) return null;
      const x = all.reduce((a, q) => a + q[0], 0) / all.length, z = all.reduce((a, q) => a + q[1], 0) / all.length;
      return { x: r1(x), z: r1(z), ...(pts.length > 2 && ch.type !== 'put_line' ? { pts: pts.map((q) => q.map(r1)) } : { r: r1(Math.max(8, ...all.map((q) => Math.hypot(q[0] - x, q[1] - z)) ) + 2) }) };
    }
    if (((ch?.type === 'add_rocks' && ch.rocks === 'line') || ch?.type === 'add_plants') && Array.isArray(ch.points)) {
      const pts = ch.points.filter((p) => fin(p?.[0]) && fin(p?.[1]));
      if (pts.length < 2) return null;
      const x = pts.reduce((a, p) => a + p[0], 0) / pts.length, z = pts.reduce((a, p) => a + p[1], 0) / pts.length;
      return { x: r1(x), z: r1(z), r: r1(Math.max(2, ...pts.map((p) => Math.hypot(p[0] - x, p[1] - z))) + 1) };
    }
    if (ch?.type === 'set_trees' && !Array.isArray(ch.points) && Array.isArray(ch.add_at)) { const p = ch.add_at.find((q) => fin(q?.[0]) && fin(q?.[1])); return p ? { x: r1(p[0]), z: r1(p[1]), r: 6 } : null; }
    if (['add_tree_area', 'set_trees', 'set_parking'].includes(ch?.type) && Array.isArray(ch.points)) {
      const pts = ch.points.filter((p) => fin(p?.[0]) && fin(p?.[1])).map((p) => [r1(p[0]), r1(p[1])]);
      if (pts.length < 3) return null;
      return { x: r1(pts.reduce((a, p) => a + p[0], 0) / pts.length), z: r1(pts.reduce((a, p) => a + p[1], 0) / pts.length), pts };
    }
    const p = fin(ch?.x) && fin(ch?.z) ? { x: ch.x, z: ch.z } : view && fin(ch?.px) && fin(ch?.py) ? fromPx(view, ch.px, ch.py) : null;
    if (!p) return null;
    const r = ch.type === 'add_plants' ? (ch.plants_as === 'bed' ? clamp(+ch.radius_m || 2, 0.5, 20) + 1 : 2) : ch.type === 'set_cliffs' ? (ch.whole_coast ? 60 : clamp(+ch.radius_m || 100, 20, 3000)) : ch.type === 'add_rocks' ? (ch.rocks === 'pile' ? clamp(+ch.radius_m || 3, 1, 20) + 1 : 2)
      : { add_tree: { small: 3, medium: 4, large: 6 }[ch.size] || 4, set_building: 10, set_water: 12, place_model: 8, remove_model: 8 }[ch.type] ?? (ch.type === 'set_trees' ? clamp(+ch.radius_m || 10, 1, 300) : clamp(+ch.radius_m || 10, 2, 80));
    return { x: r1(p.x), z: r1(p.z), r };
  }
  // A change as it's kept to be made later: in metres, and only what a change may hold
  const kept = (ch, at) => (PUTS.includes(ch.type) ? {
    ...Object.fromEntries(['type', 'x', 'z', 'points', 'from_end', 'to_end', 'to', 'building', 'width_m', 'depth_m', 'facing_deg', 'storeys', 'style', 'line', 'look', 'arch', 'rails', 'shape', 'remove'].filter((k) => ch[k] !== undefined).map((k) => [k, ch[k]])),
  } : {
    // (a car park: the one it's in, as well as its new outline)
    type: ch.type, ...(ch.type === 'set_parking' ? { ...(ch.at ? { x: ch.at[0], z: ch.at[1] } : {}), ...(at.pts ? { points: at.pts } : {}), ...(ch.remove ? { remove: true } : {}), ...(ch.surface ? { surface: ch.surface } : {}) }
      : ch.type === 'set_trees' ? { ...(at.pts ? { points: at.pts } : Array.isArray(ch.add_at) ? { add_at: ch.add_at } : ch.whole_course ? { whole_course: true } : { x: at.x, z: at.z }), ...(Array.isArray(ch.from) ? { from: ch.from } : {}), ...(fin(ch.height_m) ? { height_m: ch.height_m } : {}) }
      : at.pts ? { points: at.pts } : { x: at.x, z: at.z }),
    ...(ch.type === 'add_plants' ? { ...(Array.isArray(ch.points) ? { points: ch.points } : {}), ...(Array.isArray(ch.colors) ? { colors: ch.colors } : {}) } : {}),
    ...(ch.type === 'add_rocks' && ch.rocks === 'line' && at.pts === undefined && Array.isArray(ch.points) ? { points: ch.points } : {}),
    ...(ch.type === 'place_model' && Array.isArray(ch.outline) ? { outline: ch.outline } : {}),
    ...Object.fromEntries(['size', 'species', 'radius_m', 'density', 'height_min_m', 'height_max_m', 'building', 'water', 'banks', 'rocks', 'count', 'rows', 'rock_size_m', 'rock_look', 'plant', 'plants_as', 'color_mix', 'plant_size_m', 'spacing_m', ...(['add_rocks'].includes(ch.type) ? ['height_m'] : []), 'model', 'facing_deg', 'size_percent', 'replace_building', 'whole_coast', 'rock_color', 'face', 'broken', 'plants', 'foot'].filter((k) => ch[k] !== undefined && typeof ch[k] !== 'object').map((k) => [k, ch[k]])),
  });
  // (what a change was seen in, and how sure the assistant is of it: kept beside it)
  const seenIn = (ch) => {
    const photos = [...new Set((Array.isArray(ch?.photos) ? ch.photos : []).filter((p) => /^[\w-]{1,40}$/.test(p)))].slice(0, 6);
    return { ...(photos.length ? { photos } : {}), ...(SURE.includes(ch?.sure) ? { sure: ch.sure } : {}) };
  };
  // Changes made on the course as one change set: { set, done, skipped, looked } (set null: nothing changed)
  function makeSet(c, { changes = [], look: l = null, view = null, by, note }) {
    const before = snapshot(c), done = [], skipped = [], records = [];
    const looked = l ? look(c, l) : [];
    // (what the look was before, for taking it back alone)
    const lookWas = looked.length ? JSON.parse(before).course : null;
    changes.forEach((ch, i) => {
      try {
        const un = {}, text = place(c, ch, view, un), at = whereOf(ch, view);
        done.push(`${i + 1}. ${text}`);
        records.push({ type: ch.type, text, ...(tidy(ch.why, 200) ? { why: tidy(ch.why, 200) } : {}), ...seenIn(ch), ...(at || {}), undo: un });
      } catch (err) {
        if (!(err instanceof Wrong)) throw err;
        skipped.push(`${i + 1}. ${ch?.type}: ${err.message}`);
      }
    });
    if (!done.length && !looked.length) return { set: null, done, skipped, looked };
    const set = { id: crypto.randomUUID().slice(0, 8), at: new Date().toISOString(), by: by || 'an assistant', note: tidy(note, 400), made: done.length + looked.length, skipped: skipped.length, changes: records, look: looked, ...(lookWas ? { lookWas } : {}) };
    fs.mkdirSync(setsDir(c), { recursive: true });
    fs.writeFileSync(path.join(setsDir(c), `${set.id}.json`), before);
    history?.before(c.id);
    const st = readStore(c);
    st.sets = [set, ...st.sets];
    for (const old of st.sets.splice(KEEP_SETS)) fs.rmSync(path.join(setsDir(c), `${old.id}.json`), { force: true });
    writeStore(c, st);
    save(c, { by: set.by, note: set.note });
    log(`${c.id}: change set ${set.id} by ${set.by}: ${set.made} made, ${set.skipped} left out`);
    return { set, done, skipped, looked };
  }
  // Changes checked and kept for the player to approve: nothing is changed
  // (check: what's wrong with one, for more than its place - a survey's)
  function suggest(c, { changes = [], look: l = null, view = null, by, note, check = null }) {
    const done = [], skipped = [], items = [], at0 = new Date().toISOString();
    // (those waiting already made on it first: the same thing isn't put forward twice)
    for (const p of readStore(c).pending) if (p.change) { try { place(c, p.change, null); } catch (err) { if (!(err instanceof Wrong)) throw err; } }
    const item = (more) => ({ id: crypto.randomUUID().slice(0, 8), at: at0, by: by || 'an assistant', note: tidy(note, 400), ...more });
    if (l) { const said = look(c, l); if (said.length) { items.push(item({ type: 'look', text: `The course's look: ${said.join('; ')}`, look: l })); done.push(`Look: ${said.join('; ')}`); } }
    changes.forEach((ch, i) => {
      try {
        const bad = check?.(ch);
        if (bad) throw new Wrong(bad);
        // (made on the course as read, which is never saved: that checks it, and each against those before it)
        const text = place(c, ch, view), at = whereOf(ch, view);
        done.push(`${i + 1}. ${text}`);
        items.push(item({ type: ch.type, text, ...(tidy(ch.why, 200) ? { why: tidy(ch.why, 200) } : {}), ...seenIn(ch), ...(at || {}), change: kept(ch, at) }));
      } catch (err) {
        if (!(err instanceof Wrong)) throw err;
        skipped.push(`${i + 1}. ${ch?.type}: ${err.message}`);
      }
    });
    if (items.length) { const st = readStore(c); st.pending = [...st.pending, ...items].slice(-600); writeStore(c, st); }
    log(`${c.id}: ${items.length} changes by ${by || 'an assistant'} wait for the player`);
    return { done, skipped };
  }
  function undo(c, setId) {
    const st = readStore(c), sets = st.sets, live = sets.filter((s) => !s.undone);
    const at = setId ? sets.findIndex((s) => s.id === setId) : sets.indexOf(live[0]);
    if (at < 0 || sets[at].undone) throw new Wrong(setId ? 'No such change set, or it was taken back already' : 'No change sets to take back');
    let before;
    try { before = JSON.parse(fs.readFileSync(path.join(setsDir(c), `${sets[at].id}.json`), 'utf8')); } catch { throw new Wrong('What the course held before that change set is no longer kept'); }
    for (const k of REAL_KEYS) { if (before.real[k] !== undefined) c.real[k] = before.real[k]; else delete c.real[k]; }
    if (before.water && c.real.features) c.real.features.water = before.water;
    // (null: the map's own. Not there at all: kept before car parks were)
    if (before.parking !== undefined && c.real.features) { if (before.parking) c.real.features.parking = before.parking; else delete c.real.features.parking; }
    for (const k of SHAPE_KINDS) if (before.shapes?.[k] && c.real.features) c.real.features[k] = before.shapes[k];
    for (const k of COURSE_KEYS) { if (before.course[k] !== undefined) c.data[k] = before.course[k]; else delete c.data[k]; }
    const back = sets.slice(0, at + 1).filter((s) => !s.undone);
    // (what was put up in the game goes back change by change, newest first: the player may have put
    // up things of their own there since)
    for (const s of back) for (const ch of [...(s.changes || [])].reverse()) if (!ch.removed && ch.undo) takeStructure(c, ch.undo);
    history?.before(c.id);
    for (const s of back) s.undone = new Date().toISOString();
    writeStore(c, st);
    save(c, { kind: 'takeback' });
    log(`${c.id}: ${back.length} change set(s) taken back`);
    return { back, to: sets[at].id };
  }
  // One change of a set taken out of the course, the rest left: by what it recorded doing (place's
  // un), or - a change from before changes recorded that - by what stands where it was made
  const sameItem = (a, b) => JSON.stringify(a) === JSON.stringify(b);
  function guessUndo(c, rec) {
    if (!fin(rec.x) || !fin(rec.z)) return null;
    const d = (x, z) => Math.hypot(x - rec.x, z - rec.z);
    const nearest = (list, at, within) => {
      let best = null, bd = within;
      for (const q of list || []) { const p = at(q); if (p && d(p[0], p[1]) <= bd) { bd = d(p[0], p[1]); best = q; } }
      return best;
    };
    const mid = (pts) => [pts.reduce((a, p) => a + p[0], 0) / pts.length, pts.reduce((a, p) => a + p[1], 0) / pts.length];
    const real = c.real;
    if (rec.type === 'add_tree') { const item = nearest(real.userTrees, (t) => [t.x, t.z], 2); return item && { list: 'userTrees', item }; }
    if (rec.type === 'add_tree_area') { const item = nearest(real.treeAreas, (a) => (a.pts?.length >= 3 ? mid(a.pts) : null), 4); return item && { list: 'treeAreas', item }; }
    if (rec.type === 'tall_grass' || rec.type === 'clear_tall_grass') {
      const clear = rec.type === 'clear_tall_grass';
      const item = nearest((real.tallGrass || []).filter((g) => !!g.clear === clear && g.pts?.length === 1), (g) => g.pts[0], 2);
      return item && { list: 'tallGrass', item };
    }
    if (rec.type === 'remove_trees') {
      const marks = (real.removedTrees || []).filter((m) => d(m[0], m[1]) <= (rec.r || 10) + 0.5);
      return marks.length ? { removed: marks, userTrees: [] } : null;
    }
    return null;
  }
  // A model put up or taken down, the other way round: whether that's what this change was
  function takeStructure(c, u) {
    if (u.trees || u.species) {
      const T = c.woods();
      if (T) { if (u.trees) takeTrees(T, u.trees); for (const [k, was] of Object.entries(u.species || {})) if (T.j.species?.[k]) { T.j.species[k].model = was; T.changed = true; } }
      return true;
    }
    if (!u.shape && build.takeBack(c, u)) return true;
    if (!u.placed && !u.unplaced && !u.cliffs && !u.gone) return false;
    const S = c.structures();
    if (!S) return true;   // (the course is no longer in the game, nor what was put up)
    if (u.placed) S.j.buildings = S.j.buildings.filter((b) => b.id !== u.placed);
    if (u.unplaced && !S.j.buildings.some((b) => b.id === u.unplaced.id)) S.j.buildings.push(u.unplaced);
    if (u.gone) S.j.gone = (S.j.gone || []).filter((k) => k !== u.gone);
    if (u.cliffs) setCoast(S, [...(S.j.coast || []).filter((q) => q.id !== u.cliffs && !u.cliffsWas.some((w) => w.id === q.id)), ...u.cliffsWas]);
    S.changed = true;
    return true;
  }
  // (the whole coast's first: the game lays each over those before it)
  function setCoast(S, list) {
    if (list.length) S.j.coast = [...list.filter((q) => !q.radius), ...list.filter((q) => q.radius)]; else delete S.j.coast;
  }
  function takeOne(c, rec) {
    const real = c.real, u = rec.undo && Object.keys(rec.undo).length ? rec.undo : guessUndo(c, rec);
    if (!u) throw new Wrong(rec.undo ? 'That change is no longer on the course' : 'That change can\'t be taken out by itself: Take back the whole set instead');
    if (u.shape) { build.takeBack(c, u); return; }
    if (takeStructure(c, u)) return;
    if (u.list) {
      const L = real[u.list] || [], i = L.findIndex((q) => sameItem(q, u.item));
      if (i < 0) throw new Wrong('That change is no longer on the course');
      L.splice(i, 1);
    } else if (u.removed) {
      for (const m of u.removed) {
        const i = (real.removedTrees || []).findIndex((q) => Math.abs(q[0] - m[0]) < 0.01 && Math.abs(q[1] - m[1]) < 0.01);
        if (i >= 0) real.removedTrees.splice(i, 1);
      }
      if (u.userTrees?.length) (real.userTrees ||= []).push(...u.userTrees);
    } else if (u.building) {
      if (u.was == null) { if (real.buildingTypes) delete real.buildingTypes[u.building]; } else (real.buildingTypes ||= {})[u.building] = u.was;
    } else if (u.parking) {
      const L = lotsOf(c.sat, real), i = u.parking.now ? L.findIndex((q) => sameItem(q.pts, u.parking.now.pts)) : -1;
      if (u.parking.now && i < 0) throw new Wrong('That car park is no longer on the course');
      if (i >= 0) L.splice(i, 1, ...(u.parking.was ? [u.parking.was] : [])); else L.push(u.parking.was);
      (real.features ||= {}).parking = L;
    } else if (u.water !== undefined) {
      const list = real.features?.water || [];
      const w = sameItem(list[u.water]?.pts?.[0], u.first) ? list[u.water] : list.find((q) => sameItem(q.pts?.[0], u.first));
      if (!w) throw new Wrong('That water is no longer on the course');
      if (u.flow) w.flow = true; else delete w.flow;
      if (u.banks) w.banks = true; else delete w.banks;
    }
  }
  // The player's word on one change of a set (index, or 'look' for the set's look): keep it, or take it out
  function decideOne(c, setId, index, what) {
    const st = readStore(c), set = st.sets.find((q) => q.id === setId);
    if (!set || set.undone) throw new Wrong('No such change set, or it was taken back already');
    const now = new Date().toISOString();
    if (index === 'look') {
      if (!set.look?.length || set.lookRemoved) throw new Wrong('Nothing to decide');
      if (what === 'keep') set.lookKept = now;
      else {
        let before;
        try { before = JSON.parse(fs.readFileSync(path.join(setsDir(c), `${set.id}.json`), 'utf8')).course; } catch { throw new Wrong('What the look was before is no longer kept'); }
        for (const k of COURSE_KEYS) { if (before[k] !== undefined) c.data[k] = before[k]; else delete c.data[k]; }
        history?.before(c.id);
        set.lookRemoved = now; delete set.lookKept;
        writeStore(c, st);
        save(c, { kind: 'takeback' });
      }
    } else {
      const rec = set.changes?.[index];
      if (!rec || rec.removed) throw new Wrong('No such change, or it was taken out already');
      if (what === 'keep') rec.kept = now;
      else { takeOne(c, rec); history?.before(c.id); rec.removed = now; delete rec.kept; writeStore(c, st); save(c, { kind: 'takeback' }); }
    }
    writeStore(c, st);
    log(`${c.id}: change set ${set.id}, ${index}: ${what === 'keep' ? 'kept' : 'taken out'}`);
  }
  // ---- for the course editors (server.js: /api/courses/<id>/assistant)
  // ---------------------------------------------------------------- spots: where something will go,
  // marked for the player to check on the game's little map (mark_spot). Kept in the store's spots,
  // newest first: { id, at, by, what, x, z, width, depth, facing, why?, answer?: 'right' | 'moved' }
  const KEEP_SPOTS = 12;
  const nth = (n) => `${n}${n % 100 > 10 && n % 100 < 14 ? 'th' : ['th', 'st', 'nd', 'rd'][n % 10] || 'th'}`;
  const turn = (deg) => r1(((deg % 360) + 360) % 360);
  // (what's near it, in words)
  function nearHole(c, p) {
    const at = c.holes.flatMap((h) => [['green', h.green], ['tee', h.tee]].map(([k, q]) => ({ k, n: h.number, d: Math.hypot(q.x - p.x, q.z - p.z) }))).sort((a, b) => a.d - b.d)[0];
    return at ? `${Math.round(at.d * 1.09361)} yards from the ${nth(at.n)} ${at.k}` : '';
  }
  // (put up since: a model placed there after it was marked, and not taken down again)
  const spotDone = (st, s) => st.sets.some((q) => !q.undone && q.at >= s.at && (q.changes || []).some((ch) => ch.type === 'place_model' && !ch.removed && Math.hypot(ch.x - s.x, ch.z - s.z) <= 25));
  const spotsOf = (c, st) => (st.spots || []).map((s) => ({ ...s, near: nearHole(c, s), ...(spotDone(st, s) ? { placed: true } : {}) }));
  const onCourse = (c, x, z) => { const e = extentOf(c.grid); return x >= e.minX && x <= e.maxX && z >= e.minZ && z <= e.maxZ; };

  const editors = {
    // The player's word on a spot: { id, do: 'right' | 'move' | 'remove', x?, z?, facing? }
    spot(id, b) {
      const c = open(id), st = readStore(c), s = (st.spots || []).find((q) => q.id === String(b?.id || ''));
      if (!s) throw new Wrong('No such spot: it was marked again, or taken away');
      if (b.do === 'remove') st.spots = st.spots.filter((q) => q !== s);
      else if (b.do === 'right') s.answer = 'right';
      else if (b.do === 'move') {
        const x = fin(b.x) ? b.x : s.x, z = fin(b.z) ? b.z : s.z;
        if (!onCourse(c, x, z)) throw new Wrong('That\'s off the course');
        Object.assign(s, { x: r1(x), z: r1(z), answer: 'moved' }, fin(b.facing) ? { facing: turn(b.facing) } : {});
      } else throw new Wrong('needs id and do ("right", "move" or "remove")');
      writeStore(c, st);
      return { ok: true, spots: spotsOf(c, st) };
    },
    // { approve, sets, pending }: what the assistant did, and what waits
    // (and the wish list: what the game can't build yet, written out to paste into the Discord)
    state(id) {
      const c = open(id), st = readStore(c), w = wishlistText(c.sat, c.info, version);
      // (what each tree of a change was is for taking it back: hundreds of them, and no use to an editor)
      const sets = st.sets.map((s) => ({ ...s, changes: (s.changes || []).map((ch) => (ch.undo?.trees ? { ...ch, undo: { trees: ch.undo.trees.length } } : ch)) }));
      return { approve: !!st.approve, sets, pending: st.pending, wishlist: w, spots: spotsOf(c, st),
        // (for the little map the spots are shown on: the holes, and how far the aerial photo was moved)
        ...surveyFor(c, st),
        ...(st.spots?.length ? { holes: c.holes.map((h) => ({ n: h.number, tee: [r1(h.tee.x), r1(h.tee.z)], green: [r1(h.green.x), r1(h.green.z)] })), photoShift: Array.isArray(c.data.PhotoShift) ? c.data.PhotoShift : [0, 0] } : {}),
      };
    },
    clearWishlist(id) { return clearWishlist(open(id).sat); },
    approve(id, on) { const c = open(id), st = readStore(c); st.approve = !!on; writeStore(c, st); return { approve: st.approve }; },
    undo(id, setId) { const r = undo(open(id), setId); return { ok: true, undone: r.back.map((s) => s.id) }; },
    // Change sets put away (or back): only the list is tidier, the course is untouched.
    // { id, on } for one set; { id: 'undone', on: true } for every set taken back
    archive(id, b) {
      const c = open(id), st = readStore(c), on = b?.on !== false, now = new Date().toISOString();
      const which = b?.id === 'undone' ? st.sets.filter((q) => q.undone) : st.sets.filter((q) => q.id === String(b?.id || ''));
      if (!which.length) throw new Wrong(b?.id === 'undone' ? 'No change sets taken back' : 'No such change set');
      for (const q of which) { if (on) q.archived ||= now; else delete q.archived; }
      writeStore(c, st);
      return { ok: true, archived: on ? which.length : 0 };
    },
    // One change kept or taken out: { set, change: index | 'look', do: 'keep' | 'remove' }; change 'all'
    // with do 'keep': every change of the set not yet decided
    one(id, b) {
      if (b?.change === 'all' && b?.do === 'keep') {
        const c = open(id), st = readStore(c), set = st.sets.find((q) => q.id === String(b.set || ''));
        if (!set || set.undone) throw new Wrong('No such change set, or it was taken back already');
        const now = new Date().toISOString();
        for (const ch of set.changes || []) if (!ch.removed && !ch.kept) ch.kept = now;
        if (set.look?.length && !set.lookRemoved && !set.lookKept) set.lookKept = now;
        writeStore(c, st);
        return { ok: true };
      }
      const index = b?.change === 'look' ? 'look' : Number.isInteger(b?.change) ? b.change : -1;
      if (index === -1 || !['keep', 'remove'].includes(b?.do)) throw new Wrong('needs set, change and do ("keep" or "remove")');
      decideOne(open(id), String(b.set || ''), index, b.do);
      return { ok: true };
    },
    // The player's answers to what waits: [{ id, do: 'apply' | 'skip' }]. Those approved are made as
    // change sets (one for each call of the assistant's they came from) -> { applied, skipped, left }
    decide(id, list) {
      const c = open(id), st = readStore(c), answers = new Map((Array.isArray(list) ? list : []).map((a) => [a?.id, a?.do]));
      const yes = st.pending.filter((p) => answers.get(p.id) === 'apply'), no = st.pending.filter((p) => answers.get(p.id) === 'skip');
      const gone = new Set([...yes, ...no].map((p) => p.id)), left = [];
      let applied = 0;
      const groups = new Map();
      // (a building to model: the course doesn't change, the assistant is told it may build it)
      const builds = yes.filter((p) => p.type === 'build');
      if (builds.length) {
        const sv = readSurvey(c.sat) || noSurvey();
        sv.builds.push(...builds.map((p) => ({ id: p.id, ...p.build })));
        writeSurvey(c.sat, sv);
      }
      for (const p of yes.filter((q) => q.type !== 'build')) { const k = `${p.at}|${p.by}|${p.note}`; if (!groups.has(k)) groups.set(k, []); groups.get(k).push(p); }
      // (pending dropped first: makeSet reads and writes the store itself)
      st.pending = st.pending.filter((p) => !gone.has(p.id));
      writeStore(c, st);
      for (const g of groups.values()) {
        const l = g.find((p) => p.type === 'look')?.look || null, changes = g.filter((p) => p.change).map((p) => ({ ...p.change, why: p.why, photos: p.photos, sure: p.sure }));
        const r = makeSet(c, { changes, look: l, by: g[0].by, note: g[0].note });
        applied += r.done.length + r.looked.length;
        left.push(...r.skipped);
      }
      return { applied, skipped: no.length, left, ...(builds.length ? { agreed: builds.length } : {}) };
    },
  };
  // ---------------------------------------------------------------- the survey (lib/coursesurvey.js)
  // For the course editors: how far it is, what it could only report, and the photos its findings name
  function surveyFor(c, st) {
    const sv = readSurvey(c.sat), refs = readRefs(c.sat).photos;
    const named = new Set([...st.pending, ...st.sets.flatMap((s) => s.changes || []), ...(sv?.notes || [])].flatMap((o) => o.photos || []));
    const photos = Object.fromEntries(refs.filter((p) => named.has(p.id)).map((p) => [p.id, { file: p.file, w: p.w, h: p.h, caption: p.caption, page: p.page }]));
    const areas = areasOf(c.holes);
    // (and the pictures of the models made, shown as the photos are)
    for (const b of sv?.builds || []) { const f = named.has(pictureId(b)) && pictureFile(c.sat, b); if (f) photos[pictureId(b)] = { file: path.basename(f), w: 0, h: 0, caption: 'The model, made in Blender', page: '' }; }
    return { photos, ...(sv ? { survey: {
      state: sv.state, done: areas.filter((a) => sv.areas[a]).length, of: areas.length, next: surveyGoing(sv) ? areasLeft(sv, c.holes).map(areaName)[0] || '' : '',
      areas: areas.filter((a) => sv.areas[a]).map((a) => ({ area: areaName(a), ...sv.areas[a] })), notes: sv.notes, builds: buildsNow(c, sv, st),
    } } : {}) };
  }
  // ------------------------------------------------ what is worth modelling in Blender
  const kindOf = (b) => (b.tree ? 'tree' : b.rock ? 'rock' : b.object ? 'object' : 'building');
  // (a survey, or the same kept for a course that hasn't had one: what was agreed to be modelled is on it)
  const noSurvey = () => ({ state: 'none', id: crypto.randomUUID().slice(0, 8), at: new Date().toISOString(), by: '', buildings: true, areas: {}, seen: [], unusable: [], notes: [], builds: [] });
  // record_survey's and suggest_models' lists, checked (check: what's wrong with one's photos) and those
  // not on the list yet: every one with its size, its place or places, and why
  function modelsAsked(c, a, sv, st, check) {
    const list = (v) => (Array.isArray(v) ? v : []);
    const near = (p, q) => (p.tree || q.tree ? !!p.tree && !!q.tree && p.what.toLowerCase() === q.what.toLowerCase() : kindOf(p) === kindOf(q) && (kindOf(p) !== 'object' || p.what.toLowerCase() === q.what.toLowerCase()) && Math.hypot(p.x - q.x, p.z - q.z) < 8);
    const rocks0 = list(a.formations).map((b) => {
      const what = tidy(b?.what, 80);
      if (!what) throw new Wrong('Say what the rock formation is');
      check(what, b.photos);
      if (!Object.hasOwn(FORMATIONS, b.rock)) throw new Wrong(`${what}: rock must be one of ${Object.keys(FORMATIONS).join(', ')}`);
      const places = [[b.x, b.z], ...list(b.also_at)];
      if (places.length > 21 || !places.every((q) => Array.isArray(q) && fin(q[0]) && fin(q[1]) && onCourse(c, q[0], q[1]))) throw new Wrong(`${what}: x and z, and each of also_at (20 at most), must be on the course`);
      if (![b.width_m, b.depth_m].every((v) => fin(v) && v >= 1 && v <= 200) || !(fin(b.height_m) && b.height_m >= 0.3 && b.height_m <= 60)) throw new Wrong(`${what}: width_m and depth_m must be 1 to 200, height_m 0.3 to 60`);
      return { what, rock: b.rock, x: r1(b.x), z: r1(b.z), width: r1(b.width_m), depth: r1(b.depth_m), height: r1(b.height_m), facing: turn(fin(b.facing_deg) ? b.facing_deg : 0), places: places.map((q) => [r1(q[0]), r1(q[1])]), why: tidy(b.why, 200), ...(tidy(b.guessed, 200) ? { guessed: tidy(b.guessed, 200) } : {}), ...seenIn(b) };
    });
    const trees0 = list(a.new_trees).map((b) => {
      const what = tidy(b?.what, 80), ids = TREE_SPECIES.map((s) => s.id), T = c.woods();
      if (!what) throw new Wrong('Say what the tree is');
      check(what, b.photos);
      if (!T?.paired) throw new Wrong(`${what}: the course has to be in the game first`);
      if (!ids.includes(b.like)) throw new Wrong(`${what}: like must be one of the simulator's species`);
      const own = TREE_SPECIES.find((s) => s.label.toLowerCase() === what.toLowerCase());
      if (own) throw new Wrong(`${what}: the simulator has that one (${own.id}): set_trees`);
      if (!(fin(b.height_m) && b.height_m >= 2 && b.height_m <= 40) || !(fin(b.crown_m) && b.crown_m >= 0.5 && b.crown_m <= 40)) throw new Wrong(`${what}: height_m must be 2 to 40, crown_m 0.5 to 40`);
      const all = T.list(), circles = list(b.where).map((w) => {
        if (![w?.x, w?.z].every(fin) || !onCourse(c, w.x, w.z) || !(w.radius_m >= 1 && w.radius_m <= 300)) throw new Wrong(`${what}: each of where needs x and z on the course and radius_m 1 to 300`);
        if (list(w.from).some((k) => !ids.includes(k))) throw new Wrong(`${what}: from must be species ids`);
        const in1 = all.filter((t) => Math.hypot(t.x - w.x, t.z - w.z) <= w.radius_m && (!list(w.from).length || w.from.includes(t.kind)));
        if (!in1.length) throw new Wrong(`${what}: no ${list(w.from).join(' or ') || 'trees'} within ${w.radius_m} m of (${r1(w.x)}, ${r1(w.z)}): add_at is for ones the simulator hasn't got`);
        if (w.height_m !== undefined && !(w.height_m >= 2 && w.height_m <= 40)) throw new Wrong(`${what}: height_m must be 2 to 40`);
        return { x: r1(w.x), z: r1(w.z), radius: r1(w.radius_m), ...(w.height_m ? { height: r1(w.height_m) } : {}), ...(list(w.from).length ? { from: w.from } : {}), in: in1 };
      });
      const more = list(b.add_at);
      if (!more.every((q) => Array.isArray(q) && fin(q[0]) && fin(q[1]) && onCourse(c, q[0], q[1]))) throw new Wrong(`${what}: each of add_at must be on the course`);
      const every = b.all_of ? all.filter((t) => t.kind === b.all_of) : [];
      if (b.all_of && !every.length) throw new Wrong(`${what}: there is no ${b.all_of} on the course`);
      const stand = new Set([...every, ...circles.flatMap((w) => w.in)]), n = stand.size + more.length;
      if (!n) throw new Wrong(`${what}: say where: all_of, where or add_at`);
      // (the spot it's shown at: the one nearest a green or a tee)
      const spots = [...[...stand].map((t) => [t.x, t.z]), ...more], from = (q) => Math.min(...c.holes.flatMap((h) => [h.green, h.tee]).map((g) => Math.hypot(g.x - q[0], g.z - q[1])));
      const at = spots.map((q) => ({ q, d: from(q) })).sort((p, q) => p.d - q.d)[0].q;
      return { what, tree: true, like: b.like, x: r1(at[0]), z: r1(at[1]), width: r1(b.crown_m), depth: r1(b.crown_m), height: r1(b.height_m), facing: 0, count: n, ...(b.all_of ? { all_of: b.all_of } : {}), where: circles.map(({ in: _, ...w }) => w), add_at: more.map((q) => [r1(q[0]), r1(q[1])]),
        why: tidy(b.why, 200), ...(tidy(b.guessed, 200) ? { guessed: tidy(b.guessed, 200) } : {}), ...seenIn(b) };
    });
    const builds0 = list(a.buildings).map((b) => {
      const what = tidy(b?.what, 80);
      if (!what) throw new Wrong('Say what the building is');
      check(what, b.photos);
      if (![b.x, b.z, b.facing_deg].every(fin) || !onCourse(c, b.x, b.z)) throw new Wrong(`${what}: needs x and z on the course, and facing_deg`);
      if (![b.width_m, b.depth_m].every((v) => fin(v) && v >= 0.5 && v <= 200)) throw new Wrong(`${what}: width_m and depth_m must be 0.5 to 200`);
      return { what, x: r1(b.x), z: r1(b.z), width: r1(b.width_m), depth: r1(b.depth_m), facing: turn(b.facing_deg), why: tidy(b.why, 200), ...(tidy(b.guessed, 200) ? { guessed: tidy(b.guessed, 200) } : {}), ...seenIn(b) };
    });
    const objects0 = list(a.objects).map((b) => {
      const what = tidy(b?.what, 80), places = list(b?.places);
      if (!what) throw new Wrong('Say what it is');
      check(what, b.photos);
      if (!places.length || places.length > 40 || !places.every((q) => fin(q?.x) && fin(q?.z) && onCourse(c, q.x, q.z))) throw new Wrong(`${what}: places needs 1 to 40 spots on the course, each with x and z`);
      if (![b.width_m, b.depth_m, b.height_m].every((v) => fin(v) && v >= 0.1 && v <= 60)) throw new Wrong(`${what}: width_m, depth_m and height_m must be 0.1 to 60`);
      const at = places.map((q) => [r1(q.x), r1(q.z), turn(fin(q.facing_deg) ? q.facing_deg : 0)]);
      return { what, object: true, x: at[0][0], z: at[0][1], width: r2(b.width_m), depth: r2(b.depth_m), height: r2(b.height_m), facing: at[0][2], places: at, why: tidy(b.why, 200), ...(tidy(b.guessed, 200) ? { guessed: tidy(b.guessed, 200) } : {}), ...seenIn(b) };
    });
    // (one of the player's models stands there already)
    const put = c.structures()?.j.buildings || [];
    for (const b of [...builds0, ...rocks0]) { const p = put.find((q) => Math.hypot(q.x - b.x, q.z - b.z) < Math.max(8, Math.min(q.width || 0, q.depth || 0) / 2)); if (p) throw new Wrong(`${b.what}: ${p.type} is put up there already (get_course, put_up_in_the_game)`); }
    return [...builds0, ...rocks0, ...trees0, ...objects0].filter((b) => !sv.builds.some((q) => !q.dropped && near(b, q)) && !st.pending.some((q) => q.type === 'build' && near(b, q.build)));
  }
  const buildSaid = (c, b) => (b.tree ? `Model in Blender: ${b.what}, about ${b.height} m high, for ${b.count} tree${b.count > 1 ? 's' : ''}${b.all_of ? ` (every ${b.all_of} on the course${b.where.length || b.add_at.length ? ' and more' : ''})` : ''}, the nearest ${nearHole(c, b)}` : `Build in Blender: ${b.what}, ${b.width} x ${b.depth} m${b.height ? ` and ${b.height} m high` : ''}${b.places?.length > 1 ? `, in ${b.places.length} places` : ''}, ${nearHole(c, b)}`);
  // Put in front of the player, to say yes or no to each
  const putForward = (c, st, sv, builds, who) => {
    st.pending.push(...builds.map((b) => ({
      id: crypto.randomUUID().slice(0, 8), at: new Date().toISOString(), by: who || 'an assistant', note: 'To model in Blender', type: 'build', survey: sv.id,
      text: buildSaid(c, b), why: `${b.why}${b.guessed ? ` Guessed: ${b.guessed}` : ''}`, ...seenIn(b), x: b.x, z: b.z, r: r1(Math.max(b.width, b.depth) / 2), build: { ...b, survey: sv.id },
    })));
    writeStore(c, st);
  };
  // (what the player said yes to having modelled, and how each stands)
  function buildsNow(c, sv, st) {
    let put = [];
    try { put = [...(c.structures()?.j.buildings || []), ...(c.woods()?.models() || []).map((type) => ({ type }))]; } catch { /* a file of its can't be read: nothing known to be up */ }
    return (sv?.builds || []).filter((b) => !b.dropped).map((b) => ({ ...b, stands: stateOf(b, st.pending, put) }));
  }
  // A kind of tree modelled for the course: measured and shown (check), or put forward (offer)
  function offerTree(c, sv, b, p, a, who, w, now) {
    const file = p.glb.replace(/\\/g, '/'), m = treeModel(modsDir, ...p.id.slice(4).split('/trees/')), refs = readRefs(c.sat).photos;
    if (!m) throw new Wrong(`The game can't use ${file}: it must have something in it and be 0.5 to 100 m high`);
    const off = (v, want) => v / want > 1.25 || v / want < 0.8, notes = [
      ...(off(m.height, b.height) ? [`It is ${r1(m.height)} m high, and ${b.height} m was agreed`] : []),
      ...(off(Math.max(m.width, m.depth), b.width) ? [`Its crown is ${r1(Math.max(m.width, m.depth))} m across, and ${b.width} m was agreed`] : []),
      ...(!m.cut ? ['None of its materials is see-through: leaves need cards with an alpha mask (a cactus or a bare tree doesn\'t)'] : []),
      ...(w.triangles > 30000 ? [`It has ${w.triangles} triangles and will stand ${b.count} times: 5,000 to 30,000 is best`] : []),
    ];
    const pic = pictureFile(c.sat, b);
    if (!pic) throw new Wrong(`No picture at ${p.picture.replace(/\\/g, '/')}: render it there, the player decides from it`);
    let sent;
    try { sent = forSending(fs.readFileSync(pic)); } catch { throw new Wrong('The render can\'t be read: save it as a PNG of 8 bits a colour'); }
    const size = `${b.what}: ${r1(m.height)} m high, ${r1(Math.max(m.width, m.depth))} m across, ${w.triangles} triangles.`;
    if (a.do !== 'offer') {
      const shots = (b.photos || []).map((id) => refs.find((q) => q.id === id)).filter(Boolean).slice(0, 3);
      return { text: [size, ...notes, `The first picture is your render${shots.length ? `, the rest the photos (${shots.map((q) => q.id).join(', ')})` : ''}. Compare the crown's outline, how much sky shows through it, where the branches start, the bark and the leaves' colour. Nothing has been put forward yet.`].join('\n'),
        images: [image(sent.data, sent.type), ...shots.map((q) => { const s = forSending(fs.readFileSync(refFile(c.sat, q.file))); return image(s.data, s.type); })] };
    }
    if (w.triangles > MOST_TREE_TRIANGLES) throw new Wrong(`It has ${w.triangles} triangles: ${MOST_TREE_TRIANGLES} at most for a tree`);
    if (m.height / b.height > 2 || m.height / b.height < 0.5) throw new Wrong(`${notes[0]}. Put its size right first`);
    const st = readStore(c), left = st.pending.filter((q) => q.change?.model !== p.id);
    if (left.length !== st.pending.length) { st.pending = left; writeStore(c, st); }
    const guessed = tidy(a.guessed, 120), base = { type: 'set_trees', model: p.id, why: `Modelled in Blender from the photos.${guessed ? ` Guessed: ${guessed}` : ''}`, photos: [pictureId(b), ...(b.photos || [])], sure: b.sure };
    const r = suggest(c, { by: who, note: `Modelled in Blender: ${b.what}`, changes: [
      ...(b.all_of ? [{ ...base, whole_course: true, from: [b.all_of], x: b.x, z: b.z }] : []),
      ...b.where.map((q) => ({ ...base, x: q.x, z: q.z, radius_m: q.radius, species: b.like, ...(q.height ? { height_m: q.height } : {}), ...(q.from ? { from: q.from } : {}) })),
      ...(b.add_at.length ? [{ ...base, species: b.like, height_m: b.height, add_at: b.add_at }] : []),
    ] });
    if (!r.done.length && now.stands !== 'up') throw new Wrong(r.skipped.join('\n') || 'It couldn\'t be put forward');
    const s2 = readStore(c);
    for (const q of s2.pending.filter((o) => o.change?.model === p.id)) {
      const n = +(q.text.match(q.change.whole_course ? /\((\d+)\)/ : /^(\d+)/)?.[1] || 1);
      q.text = `${q.change.add_at ? 'Plant' : 'Draw'} ${n} tree${n > 1 ? 's' : ''} as ${b.what}${q.change.whole_course ? ` (every ${b.all_of} on the course)` : `, ${nearHole(c, q)}`}`;
    }
    writeStore(c, s2);
    b.model = p.id; b.offered = new Date().toISOString();
    writeSurvey(c.sat, sv);
    const more = buildsNow(c, sv, readStore(c)).filter((q) => q.stands === 'to build').length;
    return [size, ...notes, r.done.length ? 'It waits for the player in the course editor (AI assistant tab, Waiting for you), with your picture. Nothing on the course has changed yet.' : 'It stands on the course already: the new one shows when the course is loaded again.', ...r.done, ...(r.done.length && r.skipped.length ? ['Left out:', ...r.skipped] : []), more ? `${more} more to build: model_next.` : 'That was the last one.'].join('\n');
  }
  const surveySays = (c, sv) => {
    const left = areasLeft(sv, c.holes), st = readStore(c), photos = readRefs(c.sat).photos;
    const of = (a) => photos.filter((p) => !sv.unusable.some((u) => u.photo === p.id) && (a === GROUNDS ? p.hole == null : String(p.hole) === a)).map((p) => p.id);
    return JSON.stringify({
      survey: sv.state, areas_done: Object.keys(sv.areas).length, areas_left: left,
      ...(left.length && surveyGoing(sv) ? { next: areaName(left[0]), photos_of_it: of(left[0]) } : {}),
      photos_not_looked_at: photos.filter((p) => !sv.seen.includes(p.id)).map((p) => p.id), photos_set_aside: sv.unusable,
      waiting_for_the_player: st.pending.length, to_model_the_player_said_yes_to: buildsNow(c, sv, st).map((b) => ({ id: b.id, what: b.what, stands: b.stands })),
    }, null, 1);
  };

  // (as text there and then: the changes that follow are made on these same lists)
  const snapshot = (c) => JSON.stringify({
    real: Object.fromEntries(REAL_KEYS.filter((k) => c.real[k] !== undefined).map((k) => [k, c.real[k]])),
    water: c.real.features?.water, parking: c.real.features?.parking ?? null,
    shapes: Object.fromEntries(SHAPE_KINDS.filter((k) => c.real.features?.[k]).map((k) => [k, c.real.features[k]])),
    course: Object.fromEntries(COURSE_KEYS.filter((k) => c.data[k] !== undefined).map((k) => [k, c.data[k]])),
  });
  // (the course kept as a version before and after, lib/history.js. Where a change set is made or taken
  // back, the store is written before this and after history.before: a version knows which sets it has)
  function save(c, kept = {}) {
    c.real.edited = new Date().toISOString();
    fs.writeFileSync(c.rf, JSON.stringify(c.real));
    fs.writeFileSync(c.file, JSON.stringify(c.data, null, 1));
    c.put?.save();
    c.span?.save();
    c.wood?.save();
    history?.after(c.id, { kind: 'assistant', ...kept });
  }

  // One placed change made on c.real: what it did (a sentence), or a Wrong saying why not
  // un: filled with what it did, for taking that one change back (takeOne)
  function place(c, ch, view, un = {}) {
    if (!CHANGE_TYPES.includes(ch?.type)) throw new Wrong(`unknown type "${ch?.type}"`);
    const e = extentOf(c.grid), real = c.real, built = c.built();
    const on = (x, z) => x >= e.minX && x <= e.maxX && z >= e.minZ && z <= e.maxZ;
    const kind = SPECIES.includes(ch.species) ? ch.species : '';
    if (ch.species && !kind) throw new Wrong(`"${ch.species}" isn't a species the game has`);
    if (ch.type === 'add_rocks') return placeRocks(c, ch, view, un, on);
    if (ch.type === 'add_plants') return setPlants(c, ch, view, un, on);
    if (ch.type === 'set_trees') return changeTrees(c, ch, view, un, on);
    if (ch.type === 'set_parking') return setParking(c, ch, view, un, on);
    if (PUTS.includes(ch.type)) {
      const q = pointOf(ch, view);
      // (in metres from here on: kept so until the player says yes)
      if (q) { ch.x = r1(q.x); ch.z = r1(q.z); }
      return build[ch.type](c, ch, q, un, on);
    }
    if (ch.type === 'add_tree_area' && Array.isArray(ch.points)) {
      const pts = ch.points.filter((p) => fin(p?.[0]) && fin(p?.[1]));
      if (pts.length < 3 || pts.length > 80 || pts.length !== ch.points.length) throw new Wrong('points must be 3 to 80 [x, z] pairs');
      if (!pts.every((p) => on(p[0], p[1]))) throw new Wrong('part of that outline is off the course');
      const lo = clamp(+ch.height_min_m || 0, 2, 40), hi = clamp(+ch.height_max_m || 0, 2, 40);
      const item = { pts: pts.map((p) => [r2(p[0]), r2(p[1])]), density: ['sparse', 'medium', 'dense'].includes(ch.density) ? ch.density : 'medium', ...(kind ? { kind } : {}), ...(ch.height_max_m > 0 ? { hMin: Math.min(lo, hi), hMax: Math.max(lo, hi) } : {}) };
      (real.treeAreas ||= []).push(item);
      Object.assign(un, { list: 'treeAreas', item });
      return `a ${pts.length}-point stand of ${kind || 'the game\'s choice of'} trees`;
    }
    let p = fin(ch.x) && fin(ch.z) ? { x: ch.x, z: ch.z } : null;
    if (!p && fin(ch.px) && fin(ch.py)) {
      if (!view) throw new Wrong('px and py need "view": the id of the view they are on');
      p = fromPx(view, ch.px, ch.py);
    }
    if (!p) throw new Wrong('needs x and z, or px and py with a view');
    if (!on(p.x, p.z)) throw new Wrong(`(${r1(p.x)}, ${r1(p.z)}) is off the course`);
    const at = `at (${r1(p.x)}, ${r1(p.z)})`;
    if (ch.type === 'place_model' || ch.type === 'remove_model') return placeModel(c, ch, p, un, built);
    if (ch.type === 'set_cliffs') return setCliffs(c, ch, p, un);
    if (ch.type === 'set_building') {
      if (ch.building !== REMOVED && !BUILDINGS.includes(ch.building)) throw new Wrong(`building must be one of ${BUILDINGS.join(', ')}, or ${REMOVED}`);
      const theirs = mapStanding(c), b = theirs.find((q) => buildingTest([q], 0)(p.x, p.z))
        || theirs.map((q) => { const f = footprintInfo(q.pts); return { q, d: Math.hypot(f.cx - p.x, f.cz - p.z) }; }).filter((o) => o.d < 25).sort((a, b2) => a.d - b2.d)[0]?.q;
      if (!b) throw new Wrong(`no building within 25 m of (${r1(p.x)}, ${r1(p.z)})`);
      if (b.type === ch.building) throw new Wrong(`the building ${at} is a ${b.type} already`);
      const key = buildingKey(b);
      Object.assign(un, { building: key, was: real.buildingTypes?.[key] ?? null });
      (real.buildingTypes ||= {})[key] = ch.building;
      const was = b.type;
      b.type = ch.building;
      return ch.building === REMOVED ? `the ${was} ${at} taken out` : `the ${was} ${at} is now a ${ch.building}`;
    }
    if (ch.type === 'set_water') {
      if (!['pond', 'stream'].includes(ch.water)) throw new Wrong('water must be "pond" or "stream"');
      const list = waters(c);
      const hit = list.find(({ w }) => pointInPoly(w.pts, p.x, p.z))
        || list.map((o) => { const f = footprintInfo(o.w.pts); return { ...o, d: Math.hypot(f.cx - p.x, f.cz - p.z) }; }).filter((o) => o.d < 60).sort((a, b) => a.d - b.d)[0];
      if (!hit) throw new Wrong(`no water within 60 m of (${r1(p.x)}, ${r1(p.z)})`);
      const w = hit.w, flow = ch.water === 'stream', banks = flow && !!ch.banks;
      if (!!w.flow === flow && !!w.banks === banks) throw new Wrong(`the water ${at} is that already`);
      Object.assign(un, { water: hit.i, first: w.pts[0], flow: !!w.flow, banks: !!w.banks });
      if (flow) w.flow = true; else delete w.flow;
      if (banks) w.banks = true; else delete w.banks;
      return `the water ${at} is now a ${flow ? `stream${banks ? ' with banks' : ''}` : 'pond'}`;
    }
    // (the rest: checked as a photo's findings are - lib/photoref.js readAnswer - on a view of a metre a pixel)
    const area = { ...e, w: e.maxX - e.minX, h: e.maxZ - e.minZ };
    const type = { add_tree: 'tree', add_tree_area: 'tree_area' }[ch.type] || ch.type;
    const s = readAnswer({ findings: [{ type, x: p.x - e.minX, y: e.maxZ - p.z, size: ch.size, species: kind, radius_m: ch.radius_m, density: ch.density, height_min_m: ch.height_min_m, height_max_m: ch.height_max_m, sure: 'high' }] }, { id: '' }, area, c.grid, built).suggestions[0];
    if (!s) throw new Wrong({ tree: `a tree stands ${at} already, or a building does`, tree_area: `the ground ${at} is wooded or built on already`, remove_trees: `no trees ${at}` }[type] || `nothing to change ${at}`);
    if (type === 'tree') {
      const item = { x: r2(s.x), z: r2(s.z), size: s.size, ...(s.species ? { kind: s.species } : {}) };
      (real.userTrees ||= []).push(item);
      Object.assign(un, { list: 'userTrees', item });
      built.trees.push({ x: s.x, z: s.z, h: 13, r: 4 });
      return `a ${s.size} ${s.species || 'tree'} ${at}`;
    }
    if (type === 'tree_area') {
      const pts = Array.from({ length: 14 }, (_, i) => [r2(s.x + Math.cos((i / 14) * 2 * Math.PI) * s.r), r2(s.z + Math.sin((i / 14) * 2 * Math.PI) * s.r)]);
      const item = { pts, density: s.density, ...(s.species ? { kind: s.species } : {}), ...(s.hMin ? { hMin: s.hMin, hMax: s.hMax } : {}) };
      (real.treeAreas ||= []).push(item);
      Object.assign(un, { list: 'treeAreas', item });
      return `a ${s.density} stand of ${s.species || 'trees'} ${s.r * 2} m across ${at}`;
    }
    if (type === 'remove_trees') {
      const near = (x, z) => Math.hypot(x - s.x, z - s.z) <= s.r;
      const mineGone = (real.userTrees || []).filter((t) => near(t.x, t.z)), mine = mineGone.length;
      real.userTrees = (real.userTrees || []).filter((t) => !near(t.x, t.z));
      const gone = built.trees.filter((t) => near(t.x, t.z)), marks = gone.map((t) => [r2(t.x), r2(t.z)]);
      (real.removedTrees ||= []).push(...marks);
      Object.assign(un, { removed: marks, userTrees: mineGone });
      built.trees = built.trees.filter((t) => !near(t.x, t.z));
      const n = Math.max(gone.length, mine);
      return `${n} tree${n === 1 ? '' : 's'} taken out within ${s.r} m of (${r1(p.x)}, ${r1(p.z)})`;
    }
    const item = { pts: [[r2(s.x), r2(s.z)]], r: r2(s.r), ...(type === 'clear_tall_grass' ? { clear: true } : {}) };
    (real.tallGrass ||= []).push(item);
    Object.assign(un, { list: 'tallGrass', item });
    return `tall grass ${type === 'clear_tall_grass' ? 'cleared' : 'painted'} ${s.r * 2} m across ${at}`;
  }

  // (a rock colour in words, for the player's list)
  function rockName(hex) {
    const [r, g, b] = [1, 3, 5].map((i) => parseInt(hex.slice(i, i + 2), 16) / 255), hi = Math.max(r, g, b), lo = Math.min(r, g, b), l = (hi + lo) / 2;
    const tone = l < 0.16 ? '' : l < 0.36 ? 'dark ' : l > 0.68 ? 'pale ' : '';
    if (l < 0.16) return 'near-black rock';
    if ((hi - lo) / hi < 0.15) return `${tone}grey rock`;
    if (hi !== r) return `${tone}${g >= b ? 'greenish' : 'bluish'} rock`;
    const hue = (60 * (g - b)) / (hi - lo);
    return `${tone}${hue < 18 ? 'red-brown' : hue > 33 && l >= 0.36 ? 'golden-brown' : 'brown'} rock`;
  }
  // The sea cliffs' look, all of them or a stretch: one laid where another was takes its place
  function setCliffs(c, ch, p, un) {
    const S = c.structures();
    if (!S) throw new Wrong('This course isn\'t in the game yet: the cliffs\' look is kept with the game\'s copy of it');
    if (!fs.existsSync(path.join(gameDir, c.id, 'sea.glb'))) throw new Wrong('This course has no sea, so no sea cliffs');
    const share = (k) => { if (ch[k] === undefined) return 0; if (!fin(ch[k]) || ch[k] < 0 || ch[k] > 1) throw new Wrong(`${k} must be 0 to 1`); return r2(ch[k]); };
    if (ch.rock_color !== undefined && !/^#[0-9a-f]{6}$/i.test(ch.rock_color)) throw new Wrong('rock_color must be "#rrggbb"');
    if (ch.face !== undefined && !CLIFF_FACES.includes(ch.face)) throw new Wrong(`face must be one of ${CLIFF_FACES.join(', ')}`);
    if (ch.foot !== undefined && !['rock', 'sand'].includes(ch.foot)) throw new Wrong('foot must be "rock" or "sand"');
    const whole = ch.whole_coast === true;
    if (!whole && !(fin(ch.radius_m) && ch.radius_m >= 20 && ch.radius_m <= 3000)) throw new Wrong('set_cliffs needs radius_m (20 to 3000), or whole_coast true');
    const face = ch.face || 'smooth', item = {
      id: crypto.randomUUID().replace(/-/g, '').slice(0, 10), ...(whole ? {} : { x: r1(p.x), z: r1(p.z), radius: r1(ch.radius_m) }),
      ...(ch.rock_color ? { rock: ch.rock_color.toLowerCase() } : {}), face, broken: ch.broken === undefined && face !== 'smooth' ? 0.5 : share('broken'), plants: share('plants'), foot: ch.foot || 'sand',
    };
    const had = S.j.coast || [], was = had.filter((q) => (whole ? !q.radius : q.radius && Math.hypot(q.x - item.x, q.z - item.z) < Math.min(q.radius, item.radius) / 2));
    if (had.length - was.length >= MAX_CLIFFS) throw new Wrong(`A course takes ${MAX_CLIFFS} stretches of cliff at most`);
    if (was.some((q) => JSON.stringify({ ...q, id: 0 }) === JSON.stringify({ ...item, id: 0 }))) throw new Wrong('those cliffs look like that already');
    setCoast(S, [...had.filter((q) => !was.includes(q)), item]);
    S.changed = true;
    un.cliffs = item.id; un.cliffsWas = was;
    const some = (v, a, b, d) => (v <= 0 ? '' : v < 0.35 ? a : v < 0.7 ? b : d);
    return `${whole ? 'all the sea cliffs' : `the sea cliffs ${nearHole(c, p)}, ${Math.round(item.radius * 1.09361)} yards each way`}: ${[item.rock ? rockName(item.rock) : 'the game\'s pale rock',
      face === 'smooth' ? 'smooth' : `${some(item.broken, 'slightly ', '', 'very ')}${{ layered: 'layered', blocky: 'broken into blocks', columns: 'ribbed in columns' }[face]}`, some(item.plants, 'some plants', 'half grown over', 'mostly grown over'), `${item.foot} at the foot`].filter(Boolean).join(', ')}`;
  }

  // Trees that stand in the game made another kind, height or model, or new ones of a kind planted there
  const PLAYED = ['green', 'tee', 'fairway', 'bunker', 'water'];
  const NO_TREE = PLAYED.filter((k) => k !== 'fairway');   // (a lone tree in a fairway is real enough)
  const shapeAt = (c, x, z, kinds = PLAYED) => kinds.find((k) => (c.real.features?.[k] || []).some((f) => !f.hole && f.pts?.length >= 3 && pointInPoly(f.pts, x, z)));
  const build = builder({ Wrong, shapeAt });
  const outlineOf = (ch, on) => {
    const pts = ch.points.filter((p) => fin(p?.[0]) && fin(p?.[1])).map((p) => [r1(p[0]), r1(p[1])]);
    if (pts.length < 3 || pts.length > 80 || pts.length !== ch.points.length) throw new Wrong('points must be 3 to 80 [x, z] pairs');
    if (!pts.every((p) => on(p[0], p[1]))) throw new Wrong('part of that outline is off the course');
    return pts;
  };
  const pointOf = (ch, view) => {
    if (fin(ch.x) && fin(ch.z)) return { x: ch.x, z: ch.z };
    if (!fin(ch.px) || !fin(ch.py)) return null;
    if (!view) throw new Wrong('px and py need "view": the id of the view they are on');
    return fromPx(view, ch.px, ch.py);
  };
  function changeTrees(c, ch, view, un, on) {
    const T = c.woods(), ids = TREE_SPECIES.map((s) => s.id), height = ch.height_m;
    if (!T) throw new Wrong('This course isn\'t in the game yet: its trees are changed on the game\'s copy of it');
    if (ch.species !== undefined && !ids.includes(ch.species)) throw new Wrong('species must be one species, not a mix');
    if (ch.model !== undefined && ch.model !== 'auto' && !(isTreeModel(ch.model) && treeModel(modsDir, ...ch.model.slice(4).split('/trees/')))) throw new Wrong(`there is no tree model "${ch.model}"`);
    if (height !== undefined && !(fin(height) && height >= 2 && height <= 40)) throw new Wrong('height_m must be 2 to 40');
    const as = ch.model && ch.model !== 'auto' ? `, drawn as ${ch.model.split('/').pop().replace(/_/g, ' ')}` : ch.model ? ', drawn as the game draws them' : '';
    if (Array.isArray(ch.add_at)) {
      const pts = ch.add_at.filter((p) => fin(p?.[0]) && fin(p?.[1]));
      if (!pts.length || pts.length > 60 || pts.length !== ch.add_at.length) throw new Wrong('add_at must be 1 to 60 [x, z] pairs');
      if (!ch.species || height === undefined) throw new Wrong('add_at needs species and height_m');
      const inside = buildingTest(c.built().buildings, 1), have = T.list();
      for (const [x, z] of pts) {
        const on1 = !on(x, z) ? 'off the course' : inside(x, z) ? 'in a building' : shapeAt(c, x, z, NO_TREE) ? `on a ${shapeAt(c, x, z, NO_TREE)}` : have.some((t) => Math.hypot(t.x - x, t.z - z) < 1.5) ? 'where a tree stands already' : '';
        if (on1) throw new Wrong(`(${r1(x)}, ${r1(z)}) is ${on1}`);
      }
      addTreesAt(T, pts, { species: ch.species, model: ch.model, height }, un);
      return `${pts.length} new ${ch.species} tree${pts.length > 1 ? 's' : ''} about ${r1(height)} m high${as}, the first at (${r1(pts[0][0])}, ${r1(pts[0][1])})`;
    }
    if (ch.species === undefined && ch.model === undefined && height === undefined) throw new Wrong('say what they should be: species, height_m or model');
    const from = Array.isArray(ch.from) ? ch.from : [];
    if (!from.every((k) => ids.includes(k))) throw new Wrong('from must be species ids');
    let test, where;
    if (ch.whole_course === true) {
      test = () => true; where = 'on the course';
      // (every tree of a kind drawn as something: said once for the kind, as the game's tree designer does)
      if (from.length && ch.model !== undefined && ch.species === undefined && height === undefined) {
        const n = T.list().filter((t) => from.includes(t.kind)).length, todo = from.filter((k) => (T.j.species?.[k]?.model || 'auto') !== ch.model);
        if (!n) throw new Wrong(`no ${from.join(' or ')} on the course`);
        if (!todo.length) throw new Wrong('they are drawn as that already');
        un.species = Object.fromEntries(todo.map((k) => [k, T.j.species?.[k]?.model || 'auto']));
        for (const k of todo) ((T.j.species ||= {})[k] ||= { size: 1, density: 1 }).model = ch.model;
        T.changed = true;
        return `every ${from.join(' and ')} on the course (${n})${as}`;
      }
    } else if (Array.isArray(ch.points)) { const pts = outlineOf(ch, on); test = (x, z) => pointInPoly(pts, x, z); where = 'inside that outline'; }
    else {
      const p = pointOf(ch, view), R = +ch.radius_m;
      if (!p || !(R >= 1 && R <= 300)) throw new Wrong('set_trees needs x, z and radius_m (1 to 300), points, or whole_course');
      test = (x, z) => Math.hypot(x - p.x, z - p.z) <= R; where = `within ${r1(R)} m of (${r1(p.x)}, ${r1(p.z)})`;
    }
    const r = setTrees(T, { test, where, from, species: ch.species, model: ch.model, height }, un, (t) => new Wrong(t));
    return `${r.n} tree${r.n > 1 ? 's' : ''} ${where} (${r.was}) now ${[ch.species, height !== undefined ? `about ${r1(r.high)} m high${Math.abs(r.high / height - 1) > 0.1 ? ` (not ${r1(height)}: a tree can be made 0.4 to 2.5 times its height; for more, remove it and plant one with add_at)` : ''}` : ''].filter(Boolean).join(', ') || 'the same kind'}${as}`;
  }

  // A car park drawn, reshaped or taken out. They become the course's own, as when the course editor draws them
  function setParking(c, ch, view, un, on) {
    const lots = lotsOf(c.sat, c.real), p = pointOf(ch, view), sq = (pts) => `${Math.round(areaOf(pts))} square metres`;
    let i = -1;
    if (p) {
      i = lots.findIndex((l) => pointInPoly(l.pts, p.x, p.z));
      // (a little outside it, as a lot drawn in the wrong place is)
      if (i < 0) i = lots.map((l, k) => ({ k, d: Math.hypot(middleOf(l.pts).x - p.x, middleOf(l.pts).z - p.z) })).filter((o) => o.d < 15).sort((a, b) => a.d - b.d)[0]?.k ?? -1;
      if (i < 0) throw new Wrong(`no car park at (${r1(p.x)}, ${r1(p.z)}): leave x and z out to draw a new one`);
      // (for keeping it until the player says yes)
      ch.at = [r1(p.x), r1(p.z)];
    }
    const was = i >= 0 ? lots[i] : null, keep = (l) => { (c.real.features ||= {}).parking = l; };
    if (ch.remove) {
      if (!was) throw new Wrong('remove needs x and z inside the car park');
      un.parking = { was, now: null };
      keep(lots.filter((l) => l !== was));
      return `the car park at (${middleOf(was.pts).x}, ${middleOf(was.pts).z}), ${sq(was.pts)}, taken out`;
    }
    if (ch.surface !== undefined && !SURFACES.includes(ch.surface)) throw new Wrong(`surface must be one of ${SURFACES.join(', ')}`);
    if (!Array.isArray(ch.points) && !(was && ch.surface)) throw new Wrong('set_parking needs points, its outline');
    const pts = Array.isArray(ch.points) ? outlineOf(ch, on) : was.pts, surface = ch.surface || was?.surface || 'asphalt', size = areaOf(pts), m = middleOf(pts);
    if (crosses(pts)) throw new Wrong('that outline crosses itself: give the corners in order round it');
    if (size < 60 || size > 80000) throw new Wrong(`that is ${Math.round(size)} square metres: a car park is 60 to 80,000`);
    const over = [[m.x, m.z], ...pts].map(([x, z]) => shapeAt(c, x, z)).find(Boolean);
    if (over) throw new Wrong(`that outline lies on a ${over}`);
    const other = lots.find((l) => l !== was && shared(l.pts, pts, pointInPoly) > 0.3);
    if (other) throw new Wrong(`there is a car park there already: give x and z inside it (${middleOf(other.pts).x}, ${middleOf(other.pts).z}) to reshape it`);
    if (was && was.surface === surface && shared(was.pts, pts, pointInPoly) > 0.97) throw new Wrong('that car park is that shape already');
    const now = { pts, surface };
    // (trees on its paving: on an island of it, or not really there)
    const T = Array.isArray(ch.points) && c.woods(), on2 = T?.paired ? T.list().filter((t) => pointInPoly(pts, t.x, t.z)) : [];
    const trees = on2.length ? `. ${on2.length} of the simulator's trees stand${on2.length > 1 ? '' : 's'} on it: take out any that the photo doesn't show there (${on2.slice(0, 12).map((t) => `${t.kind} at ${r1(t.x)}, ${r1(t.z)}`).join('; ')}${on2.length > 12 ? '; ...' : ''})` : '';
    un.parking = { was, now };
    keep(was ? lots.map((l) => (l === was ? now : l)) : [...lots, now]);
    if (!was) return `${surface === 'asphalt' ? 'an' : 'a'} ${surface} car park at (${m.x}, ${m.z}), ${sq(pts)}${trees}`;
    const a = middleOf(was.pts), moved = Math.hypot(a.x - m.x, a.z - m.z);
    return `the car park at (${a.x}, ${a.z}) ${Array.isArray(ch.points) ? `reshaped: ${sq(pts)}, was ${sq(was.pts)}${moved >= 2 ? `, its middle moved ${Math.round(moved)} m` : ''}${trees}` : `is now ${surface}`}`;
  }

  // One of the player's own models put up on the course in the game, or one taken down
  function placeModel(c, ch, p, un, built) {
    const S = c.structures();
    if (!S) throw new Wrong('This course isn\'t in the game yet: models are put up on the game\'s copy of it');
    const at = `at (${r1(p.x)}, ${r1(p.z)})`;
    if (ch.type === 'remove_model') {
      const near = S.j.buildings.filter((b) => !ch.model || b.type === ch.model).map((b) => ({ b, d: Math.hypot(b.x - p.x, b.z - p.z) })).filter((o) => o.d <= 15).sort((a, b) => a.d - b.d)[0];
      if (!near) throw new Wrong(`nothing${ch.model ? ` of ${ch.model}` : ''} put up within 15 m of (${r1(p.x)}, ${r1(p.z)})`);
      S.j.buildings = S.j.buildings.filter((b) => b !== near.b);
      S.changed = true;
      un.unplaced = near.b;
      return `the ${near.b.type} at (${r1(near.b.x)}, ${r1(near.b.z)}) taken down`;
    }
    const models = modModels(modsDir), m = models.find((q) => q.model.toLowerCase() === String(ch.model || '').toLowerCase());
    if (!m) throw new Wrong(models.length ? `no model "${ch.model}": there are ${models.map((q) => q.model).join(', ')}` : 'there are no models in the player\'s mods folder');
    const size = ch.size_percent === undefined ? 1 : +ch.size_percent / 100, facing = ch.facing_deg === undefined ? 0 : +ch.facing_deg;
    if (!(size >= 0.1 && size <= 4)) throw new Wrong('size_percent must be 10 to 400');
    if (!fin(facing)) throw new Wrong('facing_deg must be a number');
    if (S.j.buildings.some((b) => b.type === m.model && Math.hypot(b.x - p.x, b.z - p.z) < 0.5)) throw new Wrong(`one stands ${at} already`);
    const item = placedModel(m, { id: crypto.randomUUID().replace(/-/g, '').slice(0, 10), x: p.x, z: p.z, facing, size });
    // (the walls that stand on the ground, in the model's own metres, its front at -y: the foundation goes
    // under those alone. The game keeps it as shares of the width and depth, seen from behind)
    if (Array.isArray(ch.outline)) item.shape = ch.outline.map(([x, y]) => [r4(-x / m.width), r4(-y / m.depth)]);
    S.j.buildings.push(item);
    S.changed = true;
    un.placed = item.id;
    let also = '';
    if (ch.replace_building) {
      const b = built.buildings.find((q) => buildingTest([q], 0)(p.x, p.z));
      const key = b && buildingKey(b), [kx, kz] = key ? key.split(',').map(Number) : [];
      // (a metre either way is the same one, as the game has it)
      const gone = key && (S.j.gone || []).some((k) => { const [x, z] = String(k).split(',').map(Number); return Math.abs(x - kx) <= 1 && Math.abs(z - kz) <= 1; });
      if (key && !gone) { (S.j.gone ||= []).push(key); un.gone = key; also = `, the ${b.type} there taken out`; }
      else also = gone ? ', the map\'s building there being out already' : ', no building of the map\'s being there';
    }
    return `${m.name} (${m.model}) put up ${at}, ${r1(item.width)} x ${r1(item.depth)} m, its front facing ${r1(item.yaw)} degrees${also}`;
  }

  // Rocks laid on c.real.rocks as one group ({ pts: [[x, z, size across], ...], look? }): a boulder,
  // a pile, a line of stones (rows deep), or a wall of them stacked ([x, z, size, lift, facing]: above
  // the wall's foot at x, z, and the way the wall looks; the game leans each on the bank behind). Stones inside a building are left out. The game lays
  // them as rocks added in its designer (the course editor's Save: trees_design.json)
  function placeRocks(c, ch, view, un, on) {
    const kind = ch.rocks || 'single';
    if (!['single', 'pile', 'line'].includes(kind)) throw new Wrong('rocks must be "single", "pile" or "line"');
    if (ch.rock_look !== undefined && !ROCK_LOOKS.includes(ch.rock_look)) throw new Wrong(`rock_look must be one of ${ROCK_LOOKS.join(', ')}`);
    const size = clamp(fin(+ch.rock_size_m) && +ch.rock_size_m > 0 ? +ch.rock_size_m : kind === 'line' ? 0.6 : 1.2, 0.3, 4);
    // (the same stones every time for the same change: a hash of where, not Math.random)
    let seed = 0;
    const rnd = () => { seed = (seed * 1664525 + 1013904223) >>> 0; return seed / 4294967296; };
    const stones = [];
    let x0, z0, said;
    if (kind === 'line') {
      const pts = Array.isArray(ch.points) ? ch.points.filter((p) => fin(p?.[0]) && fin(p?.[1])) : [];
      if (pts.length < 2 || pts.length > 40 || pts.length !== ch.points.length) throw new Wrong('a line of rocks needs points: 2 to 40 [x, z] pairs');
      if (!pts.every((p) => on(p[0], p[1]))) throw new Wrong('part of that line is off the course');
      seed = Math.abs(Math.round(pts[0][0] * 31 + pts[0][1] * 17)) >>> 0;
      const wall = ch.height_m !== undefined, high = clamp(+ch.height_m || 0, 0.5, 4);
      if (wall && !(+ch.height_m > 0)) throw new Wrong('height_m must be a height in metres, 0.5 to 4');
      if (wall && !fin(ch.facing_deg)) throw new Wrong('a wall (height_m) needs facing_deg: which way its face looks, clockwise from north');
      if (wall && high > size * 6.2) throw new Wrong(`a wall ${r1(high)} m high needs bigger stones: rock_size_m ${r1(Math.ceil(high / 0.6) / 10)} or more`);
      const rows = clamp(Math.round(+ch.rows || 1), 1, 3), step = size * (wall ? 0.85 : 0.95);
      // (each course half a stone above the one under it, and half a stone along; the bottom ones bigger)
      const courses = wall ? clamp(Math.round(high / (size * 0.5)), 1, 12) : 0, face = wall ? r1(((ch.facing_deg % 360) + 360) % 360) : 0;
      // (along a pond: the game's wall on its edge. Along a stream, or before the course is in the game: the
      // stones themselves, on the bank right at the edge, a wall's face to the water)
      const A = alongWater(c.real, pts, 3.5), back = size * (0.5 + 0.425 * (rows - 1));
      if (A && !A.flow && c.spans()) return build.wallPond(c, A, 'stone', un);
      const lines = !A ? [pts] : A.runs.map(([from, to]) => {
        const n = Math.max(1, Math.ceil((to - from) / 2));
        return Array.from({ length: n + 1 }, (_, i) => { const s = from + ((to - from) * i) / n, [x, z] = A.at(s), o = A.out(s); return [x + o[0] * back, z + o[1] * back, r1(((Math.atan2(-o[0], -o[1]) * 180) / Math.PI + 360) % 360)]; });
      });
      let len = 0;
      for (const run of lines) for (let i = 1; i < run.length; i++) {
        const [ax, az, toWater] = run[i - 1], [bx, bz] = run[i], d = Math.hypot(bx - ax, bz - az);
        if (d < 0.01) continue;
        const ux = (bx - ax) / d, uz = (bz - az) / d;
        if (wall) {
          for (let k = 0; k < courses; k++)
            for (let t = (k % 2 ? step / 2 : 0) + (i === 1 ? 0 : step / 2); t <= d + 1e-6; t += step)
              stones.push([ax + ux * t, az + uz * t, size * (1.15 - 0.3 * (k / Math.max(1, courses - 1))) * (0.85 + 0.35 * rnd()), r2(k * size * 0.5), toWater ?? face]);
          len += d;
          continue;
        }
        for (let t = i === 1 ? 0 : step / 2; t <= d + 1e-6; t += step)
          for (let r = 0; r < rows; r++) {
            const off = (r - (rows - 1) / 2) * size * 0.85, along = t + (r % 2 ? step / 2 : 0);
            if (along > d + 1e-6) continue;
            stones.push([ax + ux * along - uz * off, az + uz * along + ux * off, size * (0.8 + 0.4 * rnd())]);
          }
        len += d;
      }
      x0 = pts.reduce((a, p) => a + p[0], 0) / pts.length; z0 = pts.reduce((a, p) => a + p[1], 0) / pts.length;
      if (wall && stones.length > MAX_ROCKS) throw new Wrong(`that wall takes ${stones.length} stones, and one change lays ${MAX_ROCKS} at most: use a bigger rock_size_m, or make it in two`);
      said = wall ? `a boulder wall ${r1(len)} m long and ${r1(high)} m high (${stones.length} stones)` : `a ${rows > 1 ? `${rows}-deep ` : ''}line of ${stones.length} stones ${r1(len)} m long`;
      if (A) said += ' on the water\'s edge';
    } else {
      let p = fin(ch.x) && fin(ch.z) ? { x: ch.x, z: ch.z } : null;
      if (!p && fin(ch.px) && fin(ch.py)) {
        if (!view) throw new Wrong('px and py need "view": the id of the view they are on');
        p = fromPx(view, ch.px, ch.py);
      }
      if (!p) throw new Wrong('needs x and z, or px and py with a view');
      if (!on(p.x, p.z)) throw new Wrong(`(${r1(p.x)}, ${r1(p.z)}) is off the course`);
      x0 = p.x; z0 = p.z;
      seed = Math.abs(Math.round(p.x * 31 + p.z * 17)) >>> 0;
      if (kind === 'single') { stones.push([p.x, p.z, size]); said = `a ${r1(size)} m boulder`; }
      else {
        const rad = clamp(+ch.radius_m || 3, 1, 20), n = clamp(Math.round(+ch.count || Math.min(60, Math.round((rad * rad) / (size * size)) + 3)), 2, MAX_ROCKS);
        for (let i = 0; i < n; i++) {
          // (spread over the circle, a little closer in the middle)
          const a = rnd() * 2 * Math.PI, d = rad * Math.sqrt(rnd()) * 0.95;
          stones.push([p.x + Math.cos(a) * d, p.z + Math.sin(a) * d, size * (0.6 + 0.8 * rnd())]);
        }
        said = `a pile of ${n} stones ${r1(rad * 2)} m across`;
      }
    }
    const built = c.built(), inside = buildingTest(built.buildings, 0.5);
    const kept = stones.filter(([x, z]) => on(x, z) && !inside(x, z)).slice(0, MAX_ROCKS).map(([x, z, sz, ...up]) => [r2(x), r2(z), r2(clamp(sz, 0.3, 4)), ...up]);
    if (!kept.length) throw new Wrong(`no room for rocks at (${r1(x0)}, ${r1(z0)}): off the course or in a building`);
    const look = ch.rock_look && ch.rock_look !== 'game' ? ch.rock_look : '';
    const item = { pts: kept, ...(look ? { look } : {}) };
    (c.real.rocks ||= []).push(item);
    Object.assign(un, { list: 'rocks', item });
    return `${said}${look ? ` (${look})` : ''} at (${r1(x0)}, ${r1(z0)})${kept.length < stones.length ? `, ${stones.length - kept.length} left out (in a building or off the course)` : ''}`;
  }

  // A colour in a word or two, for the player's list
  function colorName(hex) {
    const [r, g, b] = [1, 3, 5].map((i) => parseInt(hex.slice(i, i + 2), 16) / 255), hi = Math.max(r, g, b), lo = Math.min(r, g, b), d = hi - lo;
    if (hi < 0.15) return 'near-black';
    if (d < 0.1) return hi > 0.8 ? 'white' : 'grey';
    const h = ((hi === r ? (g - b) / d : hi === g ? 2 + (b - r) / d : 4 + (r - g) / d) * 60 + 360) % 360, s = d / hi;
    if (h < 15 || h >= 342) return s < 0.6 && hi > 0.6 ? 'pink' : hi < 0.5 ? 'dark red' : 'red';
    return h < 42 ? (hi < 0.55 ? 'brown' : 'orange') : h < 68 ? (s < 0.35 && hi > 0.8 ? 'cream' : 'yellow') : h < 170 ? 'green' : h < 200 ? 'blue-green' : h < 250 ? 'blue' : h < 290 ? 'purple' : 'pink';
  }

  // Plants set on c.real.beds as one group ({ plant, colors, pts: [[x, z, size across, which colour], ...] }):
  // one, a row, or a bed filled. None in a building or a rock. The game stands them as the rocks are laid
  // (the course editor's Save: trees_design.json)
  function setPlants(c, ch, view, un, on) {
    const P = Object.hasOwn(BED_PLANTS, ch.plant || '') ? BED_PLANTS[ch.plant] : null, as = ch.plants_as || (Array.isArray(ch.points) ? (ch.points.length > 2 ? 'bed' : 'row') : fin(ch.radius_m) ? 'bed' : 'single');
    if (!P) throw new Wrong(`plant must be one of ${Object.keys(BED_PLANTS).join(', ')}`);
    if (!['single', 'row', 'bed'].includes(as)) throw new Wrong('plants_as must be "single", "row" or "bed"');
    const asked = Array.isArray(ch.colors) ? ch.colors : [], colors = (asked.length ? asked : P.color ? [P.color] : []).map((q) => String(q).toLowerCase());
    if (!colors.length) throw new Wrong(`${P.said} need colors: "#rrggbb" as the photo shows them`);
    if (colors.length > 5 || !colors.every((q) => /^#[0-9a-f]{6}$/.test(q))) throw new Wrong('colors must be 1 to 5 "#rrggbb"');
    const mix = ch.color_mix || 'mixed';
    if (!['mixed', 'drifts', 'rows'].includes(mix)) throw new Wrong('color_mix must be "mixed", "drifts" or "rows"');
    const size = clamp(+ch.plant_size_m > 0 ? +ch.plant_size_m : P.size, 0.25, 3), step = clamp(+ch.spacing_m > 0 ? +ch.spacing_m : size * 0.85, size * 0.5, 10);
    const given = Array.isArray(ch.points) ? ch.points.filter((p) => fin(p?.[0]) && fin(p?.[1])) : [];
    if (given.length !== (ch.points?.length || 0)) throw new Wrong('points must be [x, z] pairs in metres');
    const p = given.length ? null : pointOf(ch, view);
    if (!given.length && !p) throw new Wrong('needs points, or x and z, or px and py with a view');
    const [x0, z0] = p ? [p.x, p.z] : [0, 1].map((k) => given.reduce((a, q) => a + q[k], 0) / given.length);
    if (!(p ? [[p.x, p.z]] : given).every((q) => on(q[0], q[1]))) throw new Wrong(`(${r1(x0)}, ${r1(z0)}) is off the course, or part of it is`);
    let seed = Math.abs(Math.round(x0 * 31 + z0 * 17)) >>> 0;
    const rnd = () => { seed = (seed * 1664525 + 1013904223) >>> 0; return seed / 4294967296; };
    const spots = [];      // [x, z, which row]
    let said;
    if (as === 'single') { spots.push([x0, z0, 0]); said = P.one; }
    else if (as === 'row') {
      if (given.length < 2 || given.length > 40) throw new Wrong('a row needs points: 2 to 40 [x, z] pairs');
      const rows = clamp(Math.round(+ch.rows || 1), 1, 4);
      let len = 0;
      for (let i = 1; i < given.length; i++) {
        const [ax, az] = given[i - 1], [bx, bz] = given[i], d = Math.hypot(bx - ax, bz - az);
        if (d < 0.01) continue;
        const ux = (bx - ax) / d, uz = (bz - az) / d;
        for (let t = i === 1 ? 0 : step / 2; t <= d + 1e-6; t += step)
          for (let r = 0; r < rows; r++) {
            const off = (r - (rows - 1) / 2) * step * 0.9, along = t + (r % 2 ? step / 2 : 0);
            if (along <= d + 1e-6) spots.push([ax + ux * along - uz * off, az + uz * along + ux * off, r]);
          }
        len += d;
      }
      said = `a row of ${P.said} ${r1(len)} m long`;
    } else {
      const rad = clamp(+ch.radius_m || 2, 0.5, 20);
      if (!p && (given.length < 3 || given.length > 80)) throw new Wrong('a bed needs an outline of 3 to 80 points, or x, z and radius_m');
      const within = p ? (x, z) => Math.hypot(x - x0, z - z0) <= rad - size * 0.3 : (x, z) => given.reduce((t, [ax, az], i) => { const [bx, bz] = given[(i + 1) % given.length]; return (az > z) !== (bz > z) && x < ax + ((z - az) * (bx - ax)) / (bz - az) ? !t : t; }, false);
      const box = p ? [x0 - rad, z0 - rad, x0 + rad, z0 + rad] : [0, 1].map((k) => Math.min(...given.map((q) => q[k]))).concat([0, 1].map((k) => Math.max(...given.map((q) => q[k]))));
      if (((box[2] - box[0]) * (box[3] - box[1])) / (step * step) > 40 * MAX_PLANTS) throw new Wrong(`that bed is too big for plants ${r1(size)} m across: give a smaller one, or a wider spacing_m`);
      // (rows, every other one half a step along)
      for (let j = 0, z = box[1] + step * 0.4; z <= box[3]; j++, z += step * 0.87)
        for (let x = box[0] + step * (j % 2 ? 0.9 : 0.4); x <= box[2]; x += step) {
          const qx = x + (rnd() - 0.5) * step * 0.25, qz = z + (rnd() - 0.5) * step * 0.25;
          if (within(qx, qz)) spots.push([qx, qz, j]);
        }
      if (!spots.length) spots.push([x0, z0, 0]);
      said = `a bed of ${P.said}`;
    }
    if (spots.length > MAX_PLANTS) throw new Wrong(`that takes ${spots.length} plants, and one change sets ${MAX_PLANTS} at most: use bigger ones, a wider spacing_m, or two beds`);
    // (drifts: each spot the colour of the nearest of a few middles)
    const hearts = mix === 'drifts' ? Array.from({ length: colors.length * 3 }, (_, i) => { const q = spots[Math.floor(rnd() * spots.length)]; return [q[0], q[1], i % colors.length]; }) : [];
    const nearest = (x, z) => hearts.reduce((a, h) => (Math.hypot(h[0] - x, h[1] - z) < Math.hypot(a[0] - x, a[1] - z) ? h : a))[2];
    const inside = buildingTest(c.built().buildings, 0.2), stones = (c.real.rocks || []).flatMap((g) => g.pts).filter((q) => !q[3]);
    const pts = spots.map(([x, z, r]) => [r2(x), r2(z), r2(clamp(size * (0.85 + 0.3 * rnd()), 0.2, 3)), colors.length < 2 ? 0 : mix === 'rows' ? r % colors.length : mix === 'drifts' ? nearest(x, z) : Math.floor(rnd() * colors.length)])
      .filter(([x, z]) => on(x, z) && !inside(x, z) && !stones.some((q) => Math.hypot(q[0] - x, q[1] - z) < q[2] * 0.4));
    if (!pts.length) throw new Wrong(`no room for plants at (${r1(x0)}, ${r1(z0)}): in a building or in rocks`);
    const item = { plant: ch.plant, colors, pts };
    (c.real.beds ||= []).push(item);
    Object.assign(un, { list: 'beds', item });
    return `${said}, ${[...new Set(colors.map(colorName))].join(' and ')}${as === 'single' ? '' : ` (${pts.length} plants)`}, at (${r1(x0)}, ${r1(z0)})${pts.length < spots.length ? `, ${spots.length - pts.length} left out (in a building or a rock)` : ''}`;
  }

  // The course's look changed on c.data: what changed (sentences)
  function look(c, l) {
    const out = [], d = c.data;
    if (l.green_speed !== undefined) {
      if (!fin(l.green_speed) || l.green_speed < 6 || l.green_speed > 15) throw new Wrong('green_speed must be 6 to 15');
      d.DefaultStimp = r1(l.green_speed); out.push(`green speed ${d.DefaultStimp}`);
    }
    const grass = courseGrass(d);
    for (const [key, kind, name] of [['rough_height_cm', 'rough', 'rough'], ['tall_grass_height_cm', 'native', 'tall grass']]) {
      if (l[key] === undefined) continue;
      if (!fin(l[key])) throw new Wrong(`${key} must be a number`);
      const R = GRASS_RANGE[kind], sc = r2(clamp(l[key] / R.cm, R.min, R.max));
      grass[`${kind}Scale`] = sc; grass[kind] = nearestGrass(kind, sc);
      d.Grass = { rough: grass.rough, native: grass.native, roughScale: grass.roughScale, nativeScale: grass.nativeScale };
      out.push(`${name} about ${grassCm(kind, sc)} cm`);
    }
    for (const part of ['fairway', 'green']) {
      const v = l[`${part}_mowing`];
      if (v === undefined) continue;
      if (!MOWS.includes(v)) throw new Wrong(`${part}_mowing must be one of ${MOWS.join(', ')}`);
      d.Mowing = { ...courseMowing(d), [part]: v }; out.push(`${part}s mown ${v}`);
    }
    const surface = courseSurface(d);
    let coloured = false;
    for (const part of ['fairway', 'green', 'rough']) {
      const v = l[`${part}_colours`];
      if (v === undefined) continue;
      if (!['game', 'photo'].includes(v)) throw new Wrong(`${part}_colours must be "game" or "photo"`);
      surface[part] = v; coloured = true; out.push(`${part} colours from the ${v === 'photo' ? 'aerial photo' : 'game'}`);
    }
    if (coloured) { const sd = surfaceData(surface); if (sd) d.Surface = sd; else delete d.Surface; }
    if (l.trees_off !== undefined) {
      const ids = TREE_SPECIES.map((s) => s.id);
      if (!Array.isArray(l.trees_off) || !l.trees_off.every((t) => ids.includes(t))) throw new Wrong('trees_off must be a list of tree species ids');
      if (l.trees_off.length >= ids.length) throw new Wrong('trees_off can\'t turn every species off');
      if (l.trees_off.length) d.TreesOff = [...new Set(l.trees_off)]; else delete d.TreesOff;
      out.push(l.trees_off.length ? `no ${l.trees_off.join(', ')}` : 'every tree species allowed');
    }
    return out;
  }

  // ---------------------------------------------------------------- each tool: (args, who) -> text, or { text, images }

  const run = {
    list_courses() {
      let dirs = [];
      try { dirs = fs.readdirSync(coursesDir, { withFileTypes: true }).filter((d) => d.isDirectory()).map((d) => d.name); } catch { /* none */ }
      const list = dirs.filter(fileOf).map((id) => {
        try { const d = readJson(fileOf(id)); return { id, name: d.CourseName || id, location: d.Location || '', holes: (d.Holes || []).length }; } catch { return null; }
      }).filter(Boolean);
      return JSON.stringify({ courses: list }, null, 1);
    },
    get_course({ course: id }) {
      const c = open(id), e = extentOf(c.grid), d = c.data, built = c.built(), grass = courseGrass(d);
      const put = c.structures(), models = modModels(modsDir);
      const count = (list, key) => list.reduce((o, v) => { o[v[key]] = (o[v[key]] || 0) + 1; return o; }, {});
      return JSON.stringify({
        id, name: c.info.name, location: c.info.location, latitude: c.info.lat, longitude: c.info.lon,
        space: 'x east, z north, metres', extent: Object.fromEntries(Object.entries(e).map(([k, v]) => [k, Math.round(v)])),
        holes: c.holes.map((h) => ({ hole: h.number, par: h.par, tee: { x: r1(h.tee.x), z: r1(h.tee.z) }, green: { x: r1(h.green.x), z: r1(h.green.z) }, length_m: Math.round(Math.hypot(h.tee.x - h.green.x, h.tee.z - h.green.z)) })),
        look: {
          green_speed: d.DefaultStimp || 10, rough_height_cm: grassCm('rough', grass.roughScale), tall_grass_height_cm: grassCm('native', grass.nativeScale),
          mowing: courseMowing(d), colours: courseSurface(d), trees_off: d.TreesOff || [],
        },
        trees: { total: built.trees.length, added_singly: (c.real.userTrees || []).length, stands_added: (c.real.treeAreas || []).length, taken_out: (c.real.removedTrees || []).length },
        ...(c.woods()?.paired ? { trees_in_the_game: kindsSaid(c.woods().list()) } : {}),
        car_parks: lotsOf(c.sat, c.real).slice(0, 30).map((l) => ({ ...middleOf(l.pts), square_metres: Math.round(areaOf(l.pts)), surface: l.surface, outline: l.pts })),
        rocks_added: (c.real.rocks || []).map((g) => ({ stones: g.pts.length, at: [r1(g.pts.reduce((a, p) => a + p[0], 0) / g.pts.length), r1(g.pts.reduce((a, p) => a + p[1], 0) / g.pts.length)], ...(g.look ? { look: g.look } : {}) })),
        planting_added: (c.real.beds || []).map((g) => ({ plant: g.plant, colors: g.colors, plants: g.pts.length, at: [0, 1].map((k) => r1(g.pts.reduce((a, p) => a + p[k], 0) / g.pts.length)) })),
        tall_grass_strokes: (c.real.tallGrass || []).length,
        buildings: { count: mapStanding(c).length, by_type: count(mapStanding(c), 'type'), list: mapStanding(c).slice(0, 80).map((b) => { const f = fromOutline(b.pts); return { type: b.type, x: f.x, z: f.z, width_m: r1(f.width), depth_m: r1(f.depth) }; }) },
        ...(put && fs.existsSync(path.join(gameDir, c.id, 'sea.glb')) ? { sea_cliffs: put.j.coast?.length ? put.j.coast : 'as the game makes them: pale sand-coloured rock, smooth, bare (set_cliffs)' } : {}),
        put_up_in_the_game: put ? put.j.buildings.slice(0, 80).map((b) => ({ what: b.type, x: r1(b.x), z: r1(b.z), facing_deg: r1(b.yaw || 0), width_m: r1(b.width), depth_m: r1(b.depth), ...(b.storeys ? { storeys: b.storeys } : {}), ...(b.style ? { style: b.style } : {}) })) : 'the course is not in the game',
        ...(put ? { fences_walls_and_roads_put_up: linesSaid(c).slice(0, 80), bridges: bridgesSaid(c).slice(0, 40) } : {}),
        spots: spotsOf(c, readStore(c)).map((s) => ({ what: s.what, x: s.x, z: s.z, width_m: s.width, depth_m: s.depth, facing_deg: s.facing, near: s.near, the_player_says: s.answer === 'right' ? 'this is right' : s.answer === 'moved' ? 'moved it: this is where they want it' : 'nothing yet', ...(s.placed ? { put_up: true } : {}) })),
        water: waters(c).slice(0, 80).map(({ w }) => { const f = footprintInfo(w.pts); return { kind: w.flow ? 'stream' : 'pond', ...(w.banks ? { banks: true } : {}), x: r1(f.cx), z: r1(f.cz) }; }),
        shapes: Object.fromEntries(Object.entries(c.real.features || {}).map(([k, v]) => [k, v.length])),
        reference_photos: readRefs(c.sat).photos.length,
        change_sets: readStore(c).sets.filter((s) => !s.undone).length, changes_waiting_for_the_player: readStore(c).pending.length,
        the_game_has: { tree_species: Object.fromEntries([...TREE_MIXES.filter((m) => m.id !== 'auto'), ...TREE_SPECIES].map((s) => [s.id, s.label + (s.about ? `: ${s.about}` : '')])), building_types: BUILDINGS },
        the_players_models: models.slice(0, 80).map((m) => ({ model: m.model, name: m.name, mod: m.mod, kind: m.object ? 'object' : 'building', width_m: r2(m.width), depth_m: r2(m.depth), height_m: r2(m.height) })),
      }, null, 1);
    },
    async view_course_area(a) {
      const c = open(a.course), area = viewArea(c, a), layer = ['built', 'both'].includes(a.layer) ? a.layer : 'aerial';
      const built = layer === 'aerial' ? { buildings: [], trees: [] } : { ...c.built(), buildings: standing(c), lots: lotsOf(c.sat, c.real), marks: strips(c) };
      let pics;
      try { pics = await aerial(area, c.geo, { pos: null }, layer === 'aerial' ? built : { ...built, tall: tallGrassAt(c.sat, c.real) }); } catch (err) { throw new Wrong(`The aerial photo couldn't be fetched (${err.message}): try again`); }
      const mpp = (area.maxX - area.minX) / area.w, inView = (p) => p.x >= area.minX && p.x <= area.maxX && p.z >= area.minZ && p.z <= area.maxZ;
      const px = (p) => { const [u, v] = toPx(area, p.x, p.z); return `(${u}, ${v})`; };
      const lines = [
        `view: ${viewId(area)}`,
        `${area.w} x ${area.h} pixels, north up, ${r4(mpp)} m a pixel: ${Math.round(area.maxX - area.minX)} m across.`,
        `A pixel (px, py) is x = ${area.minX} + px * ${r4(mpp)}, z = ${area.maxZ} - py * ${r4(mpp)}. Or pass view and px, py to edit_course.`,
        ...c.holes.filter((h) => inView(h.tee) || inView(h.green)).map((h) => `Hole ${h.number} (par ${h.par}): ${inView(h.tee) ? `tee at pixel ${px(h.tee)}` : 'tee out of view'}, ${inView(h.green) ? `green at pixel ${px(h.green)}` : 'green out of view'}`),
      ];
      if (layer !== 'aerial') {
        const bs = built.buildings.map((b) => ({ ...footprintInfo(b.pts), type: b.put ? `${b.type.startsWith('mod:') ? `model ${b.type}` : b.type} (put up)` : b.type })).filter((b) => inView({ x: b.cx, z: b.cz }));
        lines.push(`The simulator has ${built.trees.filter(inView).length} trees here (green circles)${bs.length ? ` and these buildings (orange): ${bs.slice(0, 30).map((b) => `${b.type} at pixel ${px({ x: b.cx, z: b.cz })}`).join('; ')}` : ' and no buildings'}. Tall grass is yellow. Fences, walls and roads put up are purple, bridges put up pink.`);
        const lots = built.lots.filter((l) => l.pts.some(([x, z]) => inView({ x, z })) || inView(middleOf(l.pts)));
        lines.push(lots.length ? `Car parks it has (blue): ${lots.map((l) => `${l.surface}, ${Math.round(areaOf(l.pts))} square metres, middle at pixel ${px(middleOf(l.pts))}`).join('; ')}.` : 'It has no car park here.');
        const woods = c.woods(), ts = woods?.paired ? woods.list().filter(inView) : [];
        if (ts.length) lines.push(`Their kinds in the game: ${kindsSaid(ts)}.${ts.length <= 60 ? ` One by one: ${ts.map((t) => `${t.kind} ${Math.round(t.h)} m at pixel ${px(t)}`).join('; ')}.` : area.maxX - area.minX > 200 ? ' A smaller view (size_m 150) lists them one by one.' : ''}`);
      }
      return { text: lines.join('\n'), images: [...(layer !== 'built' ? [image(pics.aerial)] : []), ...(layer !== 'aerial' ? [image(pics.map)] : [])] };
    },
    list_reference_photos({ course: id }) {
      const c = open(id), s = refsState(c.sat);
      return JSON.stringify({
        photos: s.photos.map((p) => ({ id: p.id, caption: p.caption, hole: p.hole, taken_at: p.pos, facing_deg: p.heading, placed_by: p.posFrom, from: p.page || p.source, credit: p.credit, size: `${p.w}x${p.h}`, ...(p.summary ? { seen_before: p.summary } : {}) })),
        search: s.job.state === 'run' ? s.job.message : 'not running',
      }, null, 1);
    },
    view_reference_photo({ course: id, photo }) {
      const c = open(id), p = readRefs(c.sat).photos.find((q) => q.id === photo);
      if (!p) throw new Wrong('No such photo: list_reference_photos gives the ids');
      const sent = forSending(fs.readFileSync(refFile(c.sat, p.file)));
      const sv = readSurvey(c.sat);
      if (surveyGoing(sv) && !sv.seen.includes(p.id)) { sv.seen.push(p.id); writeSurvey(c.sat, sv); }
      const where = p.pos ? `Taken at (${p.pos.x}, ${p.pos.z})${fin(p.heading) ? `, facing ${p.heading} degrees from north` : ''} (placed by ${p.posFrom}).` : 'Where it was taken is not known: place_reference_photo records it once you have worked it out.';
      return { text: [p.caption && `Caption: ${p.caption}`, p.hole ? `Hole ${p.hole}.` : 'Hole not known.', where, p.page && `From ${p.page}`, p.credit && `Credit: ${p.credit}`].filter(Boolean).join('\n'), images: [image(sent.data, sent.type)] };
    },
    async find_reference_photos({ course: id }) {
      const c = open(id), before = readRefs(c.sat).photos.length;
      const r = findPhotos(c.sat, c.info, c.ctx, (m) => log(`${id}: ${m}`));
      if (r.error) throw new Wrong(r.error);
      const done = await Promise.race([refsJob(c.sat), new Promise((res) => setTimeout(() => res(null), 110000))]);
      const now = readRefs(c.sat).photos.length;
      return done ? `${now - before} new photos (${now} in all). ${refsState(c.sat).job.message}.` : `Still looking after two minutes: ${now - before} new photos so far. list_reference_photos shows when it's done.`;
    },
    async add_reference_photo(a) {
      const c = open(a.course);
      const buf = await (download || fetchPicture)(String(a.url || ''));
      const r = addPhoto(c.sat, buf, { source: 'assistant', url: a.url, page: /^https?:\/\//.test(a.page || '') ? a.page : a.url, caption: a.caption, credit: a.credit, ...(Number.isInteger(a.hole) ? { hole: a.hole } : {}) }, c.ctx);
      if (r.error) throw new Wrong(r.error);
      return `${r.already ? 'That picture was kept already' : 'Kept'}: photo ${r.photo.id}, ${r.photo.w}x${r.photo.h}${r.photo.hole ? `, hole ${r.photo.hole}` : ''}.`;
    },
    place_reference_photo(a) {
      const c = open(a.course);
      const r = updatePhoto(c.sat, a.photo, { ...(fin(a.x) && fin(a.z) ? { pos: { x: a.x, z: a.z } } : {}), ...(fin(a.heading) ? { heading: a.heading } : {}), ...(Number.isInteger(a.hole) ? { hole: a.hole } : {}) }, c.ctx);
      if (r.error) throw new Wrong(r.error);
      return JSON.stringify({ id: r.photo.id, hole: r.photo.hole, taken_at: r.photo.pos, facing_deg: r.photo.heading });
    },
    edit_course(a, who) {
      const c = open(a.course), changes = Array.isArray(a.changes) ? a.changes : [], l = a.look && typeof a.look === 'object' ? a.look : null;
      if (!changes.length && !l) throw new Wrong('Nothing to do: give changes, look, or both');
      if (changes.length > MAX_CHANGES) throw new Wrong(`${MAX_CHANGES} changes at most in one call`);
      const view = a.view ? viewFromId(a.view) : null;
      if (a.view && !view) throw new Wrong('That isn\'t a view id: view_course_area gives one');
      const left = (skipped) => (skipped.length ? ['Left out:', ...skipped] : []);
      const sv = readSurvey(c.sat), surveying = surveyGoing(sv);
      if (a.mode === 'suggest' || surveying || readStore(c).approve) {
        const refs = surveying ? readRefs(c.sat) : null;
        const check = surveying ? (ch) => (tidy(ch?.why, 200) ? badPhotos(sv, refs, ch.photos) : 'needs "why": what the photo shows against what the simulator has') : null;
        const r = suggest(c, { changes, look: l, view, by: who, note: a.note, check });
        if (!r.done.length) return `Nothing to suggest.\n${left(r.skipped).join('\n')}`;
        return [`${r.done.length} changes wait for the player to approve in the course editor (its AI assistant panel). Nothing on the course has changed yet${surveying ? ': a survey is under way (survey_course with do "stop" ends it)' : a.mode === 'suggest' ? '' : ': the player has asked to approve each change first'}.`, ...r.done, ...left(r.skipped)].join('\n');
      }
      const r = makeSet(c, { changes, look: l, view, by: who, note: a.note });
      if (!r.set) return `Nothing changed.\n${left(r.skipped).join('\n')}`;
      return [`Change set ${r.set.id}: ${r.set.made} made${r.skipped.length ? `, ${r.skipped.length} left out` : ''}. undo_changes takes it back.`, ...(r.looked.length ? [`Look: ${r.looked.join('; ')}.`] : []), ...r.done, ...left(r.skipped)].join('\n');
    },
    mark_spot(a, who) {
      const c = open(a.course), view = a.view ? viewFromId(a.view) : null, what = tidy(a.what, 80);
      if (!what) throw new Wrong('Say what goes there');
      const p = fin(a.x) && fin(a.z) ? { x: a.x, z: a.z } : view && fin(a.px) && fin(a.py) ? fromPx(view, a.px, a.py) : null;
      if (!p) throw new Wrong('needs x and z, or px and py with a view');
      if (!onCourse(c, p.x, p.z)) throw new Wrong(`(${r1(p.x)}, ${r1(p.z)}) is off the course`);
      if (![a.width_m, a.depth_m].every((v) => fin(v) && v >= 0.05 && v <= 200)) throw new Wrong('width_m and depth_m must be 0.05 to 200');
      if (!fin(a.facing_deg)) throw new Wrong('facing_deg must be a number');
      const st = readStore(c), s = { id: crypto.randomUUID().slice(0, 8), at: new Date().toISOString(), by: who || 'an assistant', what, x: r1(p.x), z: r1(p.z), width: r2(a.width_m), depth: r2(a.depth_m), facing: turn(a.facing_deg), ...(tidy(a.why, 200) ? { why: tidy(a.why, 200) } : {}) };
      st.spots = [s, ...(st.spots || []).filter((q) => q.what.toLowerCase() !== what.toLowerCase())].slice(0, KEEP_SPOTS);
      writeStore(c, st);
      return `Marked ${what} at (${s.x}, ${s.z}), ${nearHole(c, s)}, ${s.width} x ${s.depth} m, its front facing ${s.facing} degrees. Nothing on the course has changed. Ask the player to check the little map in the game: How to > Build something from your photos > Check where it goes, or the course editor's AI assistant tab. Wait for them to say they have, then read their answer in get_course (spots).`;
    },
    survey_course(a, who) {
      const c = open(a.course), want = a.do || 'go';
      let sv = readSurvey(c.sat);
      if (want === 'stop') {
        if (!surveyGoing(sv)) throw new Wrong('No survey is under way');
        sv.state = 'stopped';
        writeSurvey(c.sat, sv);
        return `The survey is stopped. What it found stays for the player to approve.\n${surveySays(c, sv)}`;
      }
      const resumed = want === 'go' && sv && !['done', 'none'].includes(sv.state) && areasLeft(sv, c.holes).length > 0;
      if (want === 'go' && sv?.state === 'done') return `This course has been surveyed: do "restart" goes round it again.\n${surveySays(c, sv)}`;
      if (resumed) sv.state = 'going';
      // (begun again: what the player agreed to have built is still agreed)
      else sv = { state: 'going', id: crypto.randomUUID().slice(0, 8), at: new Date().toISOString(), by: who || 'an assistant', buildings: a.buildings !== false, areas: {}, seen: [], unusable: [], notes: [], builds: sv?.builds || [] };
      writeSurvey(c.sat, sv);
      log(`${c.id}: survey ${resumed ? 'gone on with' : 'begun'} by ${who || 'an assistant'}`);
      return `${resumed ? 'Going on with the survey.' : 'Survey begun.'}\n${surveySays(c, sv)}\n\n${METHOD(sv.buildings)}`;
    },
    record_survey(a, who) {
      const c = open(a.course), sv = readSurvey(c.sat);
      if (!surveyGoing(sv)) throw new Wrong('No survey is under way: survey_course starts one');
      const area = a.hole === undefined ? GROUNDS : String(a.hole);
      if (!areasOf(c.holes).includes(area)) throw new Wrong(`This course has no hole ${a.hole}`);
      const summary = tidy(a.summary, 400), trees = tidy(a.trees_compared, 400), parks = tidy(a.car_parks_compared, 400);
      if (!summary) throw new Wrong('Give a summary: what was compared and found');
      if (!trees) throw new Wrong('Compare the trees here first, kinds and heights too, and say how they compare in trees_compared');
      if (area === GROUNDS && !parks) throw new Wrong('Compare every car park with the aerial photo first (view_course_area, layer "both", zoomed in on each), and say how they compare in car_parks_compared');
      const list = (v) => (Array.isArray(v) ? v : []), refs = readRefs(c.sat), has = (id) => refs.photos.some((p) => p.id === id);
      for (const u of list(a.unusable)) {
        if (!has(u?.photo)) throw new Wrong(`No photo "${u?.photo}" is kept for this course`);
        sv.unusable = [...sv.unusable.filter((q) => q.photo !== u.photo), { photo: u.photo, why: tidy(u.why, 200) }];
      }
      const check = (what, photos) => { const bad = badPhotos(sv, refs, photos); if (bad) throw new Wrong(`${what}: ${bad}`); };
      // (all of it checked before any of it is kept)
      if (list(a.photos).length) check('photos', a.photos);
      const notes = list(a.report_only).map((n) => { check(`"${tidy(n?.text, 60)}"`, n?.photos); return { area, text: tidy(n.text, 300), ...seenIn(n) }; }).filter((n) => n.text);
      const st = readStore(c), now = new Date().toISOString();
      if (list(a.buildings).length && !sv.buildings) throw new Wrong('This survey is of trees and scenery only: leave buildings out');
      const builds = modelsAsked(c, a, sv, st, check), had = [...st.pending.filter((p) => p.type === 'build').map((p) => p.build), ...sv.builds].filter((b) => b.survey === sv.id);
      const many = (k) => [...had, ...builds].filter((b) => kindOf(b) === k).length;
      if (many('tree') > MAX_TREE_KINDS) throw new Wrong(`A survey puts forward ${MAX_TREE_KINDS} new kinds of tree at most: the ones most noticed`);
      if (many('building') > MAX_BUILDS) throw new Wrong(`A survey puts forward ${MAX_BUILDS} buildings at most: keep the ones most noticed`);
      if (many('rock') > MAX_FORMATIONS) throw new Wrong(`A survey puts forward ${MAX_FORMATIONS} rock formations at most: use also_at for more like one of them`);
      if (many('object') > MAX_OBJECTS) throw new Wrong(`A survey puts forward ${MAX_OBJECTS} kinds of object at most: one model can stand in many places`);
      if (builds.length) putForward(c, st, sv, builds, who);
      sv.notes = [...sv.notes.filter((n) => n.area !== area), ...notes];
      sv.areas[area] = { at: now, summary, trees, ...(parks ? { car_parks: parks } : {}), ...seenIn({ photos: a.photos }) };
      const left = areasLeft(sv, c.holes);
      if (!left.length) sv.state = 'done';
      writeSurvey(c.sat, sv);
      log(`${c.id}: survey: ${areaName(area)} done, ${left.length} left`);
      return `${left.length ? `Recorded. Next: ${areaName(left[0])}.` : 'Recorded, and that was the last: the survey is done. Tell the player what you found, which holes had no usable photo, and what you could only report. ' + NEXT}\n${surveySays(c, sv)}`;
    },
    suggest_models(a, who) {
      const c = open(a.course), had = readSurvey(c.sat), sv = had || noSurvey(), st = readStore(c), refs = readRefs(c.sat);
      // (only a survey under way asks that each photo was looked at in it)
      const known = surveyGoing(sv) ? sv : { ...sv, seen: refs.photos.map((p) => p.id) };
      const builds = modelsAsked(c, a, sv, st, (what, photos) => { const bad = badPhotos(known, refs, photos); if (bad) throw new Wrong(`${what}: ${bad}`); });
      if (!builds.length) throw new Wrong('Nothing new: give buildings, formations, new_trees or objects that aren\'t on the list already (model_next, or waiting for the player)');
      if (a.player_asked === true) { sv.builds.push(...builds.map((b) => ({ id: crypto.randomUUID().slice(0, 8), ...b, survey: sv.id }))); writeSurvey(c.sat, sv); return `On the list: ${builds.map((b) => b.what).join(', ')}. Call model_next to build them, one at a time. The player approves each finished model before it stands on the course.`; }
      if (!had) writeSurvey(c.sat, sv);
      putForward(c, st, sv, builds, who);
      return `${builds.length} wait${builds.length > 1 ? '' : 's'} for the player's yes in the course editor (AI assistant tab, To model in Blender): ${builds.map((b) => buildSaid(c, b)).join('; ')}. Nothing is built until they say yes.`;
    },
    model_next(a) {
      const c = open(a.course), sv = readSurvey(c.sat), st = readStore(c), all = buildsNow(c, sv, st);
      if (!all.length) throw new Wrong(`Nothing to model: the player hasn't said yes to a building, rock formation or kind of tree on this course${st.pending.some((p) => p.type === 'build') ? '. Some wait for their answer in the course editor (AI assistant tab, To model in Blender)' : '. survey_course finds them, and the player says yes or no to each'}`);
      if (a.id && !all.some((b) => b.id === a.id)) throw new Wrong(`No "${a.id}" on the list: ${all.map((b) => `${b.id} (${b.what}, ${b.stands})`).join('; ')}`);
      if (a.do === 'drop' && !a.id) throw new Wrong('Say which one: its id');
      const next = a.id ? all.find((b) => b.id === a.id) : all.find((b) => b.stands === 'to build');
      if (!next) return `Nothing is left to build. ${all.map((b) => `${b.what} (${b.id}): ${b.stands}`).join('; ')}. One that is "not up" was skipped or taken down by the player: ask them what to change, then call this with its id.`;
      const b = sv.builds.find((q) => q.id === next.id);
      if (a.do === 'drop') {
        if (next.stands === 'waiting' || next.stands === 'up') throw new Wrong(`${b.what} is ${next.stands === 'up' ? `up on the course: ${b.tree ? 'set_trees with model "auto"' : 'remove_model'} takes it down` : 'waiting for the player in the course editor: they can skip it there'}`);
        b.dropped = new Date().toISOString();
        writeSurvey(c.sat, sv);
        return `${b.what} is off the list.`;
      }
      if (!modsDir) throw new Wrong('The player\'s mods folder isn\'t known here');
      if (!c.structures()) throw new Wrong('This course isn\'t in the game yet: a model is put up on the game\'s copy of it');
      const p = places(c.sat, modsDir, c.info.name, b);
      writeSurvey(c.sat, sv);
      // (Blender writes into both)
      fs.mkdirSync(p.dir, { recursive: true });
      fs.mkdirSync(path.dirname(p.picture), { recursive: true });
      const kept = readRefs(c.sat).photos, more = all.filter((q) => q.stands === 'to build' && q.id !== b.id).length;
      return `${next.stands === 'to build' ? '' : `(This one has been built: ${next.stands}. Its files are written over, so only go on if the player asked for a change.)\n\n`}${(b.tree ? treeBrief : brief)(b, p, { near: nearHole(c, b), name: c.info.name, photos: (b.photos || []).filter((id) => kept.some((q) => q.id === id)) })}\n\nAfter this one: ${more} more.`;
    },
    offer_model(a, who) {
      const c = open(a.course), sv = readSurvey(c.sat), st = readStore(c), now = buildsNow(c, sv, st).find((q) => q.id === a.id), b = now && sv.builds.find((q) => q.id === a.id);
      if (!b) throw new Wrong(`No "${a.id}" on the list: model_next gives the ids`);
      if (!b.file) throw new Wrong('Call model_next with this id first: it says where the files go');
      const p = places(c.sat, modsDir, c.info.name, b), file = p.glb.replace(/\\/g, '/');
      if (!fs.existsSync(p.glb)) throw new Wrong(`No model at ${file}: export it there`);
      let w;
      try { w = glbWeight(p.glb); } catch (err) { throw new Wrong(`${file} can't be read (${err.message}): export it again as glTF Binary`); }
      if (w.packed.length) throw new Wrong(`The model is compressed (${w.packed.join(', ')}) and the game can't read that: export it with compression off`);
      if (b.tree) return offerTree(c, sv, b, p, a, who, w, now);
      const m = modModels(modsDir).find((q) => q.model === p.id);
      if (!m) throw new Wrong(`The game can't use ${file}: it must have something in it, be 0.05 to 200 m, and not be flat`);
      const high = b.rock ? b.height + (inSea(b) ? SEA_DEEP : 0) : b.object ? b.height : 0, ground = b.rock || b.object, off = (v, want) => v / want > 1.25 || v / want < 0.8;
      const notes = [
        ...(off(m.width, b.width) || off(m.depth, b.depth) ? [`It is ${r1(m.width)} x ${r1(m.depth)} m, and ${b.width} x ${b.depth} m was agreed${!off(m.width, b.depth) && !off(m.depth, b.width) ? ': it looks turned a quarter round, its front must face -Y' : ''}`] : []),
        ...(high && off(m.height, high) ? [`It is ${r1(m.height)} m high, and about ${r1(high)} m was expected${inSea(b) ? ` (${SEA_DEEP} m of it under water)` : ''}`] : []),
        ...(!ground && !a.outline ? ['No outline was given: the foundation goes under the whole rectangle, canopies and porches too'] : []),
        ...(w.triangles > 100000 ? [`It has ${w.triangles} triangles: under 100,000 is better`] : []),
      ];
      if (a.outline !== undefined) {
        const o = a.outline, area = Array.isArray(o) && o.every((q) => Array.isArray(q) && q.length === 2 && q.every(fin)) ? Math.abs(o.reduce((n, [x, y], i) => n + x * o[(i + 1) % o.length][1] - o[(i + 1) % o.length][0] * y, 0)) / 2 : 0;
        if (ground) throw new Wrong('outline is for buildings: leave it out');
        if (!area || o.length < 3 || o.length > 60 || area < 0.1 * m.width * m.depth) throw new Wrong('outline must be 3 to 60 [x, y] corners, in order, round the walls that stand on the ground');
        if (o.some(([x, y]) => Math.abs(x) > m.width / 2 + 0.3 || Math.abs(y) > m.depth / 2 + 0.3)) throw new Wrong(`outline goes outside the model: x is within ${r1(m.width / 2)} m of the middle and y within ${r1(m.depth / 2)} m`);
      }
      const pic = pictureFile(c.sat, b);
      if (!pic) throw new Wrong(`No picture at ${p.picture.replace(/\\/g, '/')}: render it there, the player decides from it`);
      let sent;
      try { sent = forSending(fs.readFileSync(pic)); } catch { throw new Wrong('The render can\'t be read: save it as a PNG of 8 bits a colour'); }
      const size = `${b.what}: ${r1(m.width)} x ${r1(m.depth)} m, ${r1(m.height)} m high, ${w.triangles} triangles.`;
      if (a.do !== 'offer') {
        const shots = (b.photos || []).map((id) => readRefs(c.sat).photos.find((q) => q.id === id)).filter(Boolean).slice(0, 3);
        return { text: [size, ...notes, `The first picture is your render${shots.length ? `, the rest the photos (${shots.map((q) => q.id).join(', ')})` : ''}. Compare the outline, the roof or the rock's breaks, the openings and the colours. Nothing has been put forward yet.`].join('\n'), images: [image(sent.data, sent.type), ...shots.map((q) => { const s = forSending(fs.readFileSync(refFile(c.sat, q.file))); return image(s.data, s.type); })] };
      }
      if (w.triangles > MOST_TRIANGLES) throw new Wrong(`It has ${w.triangles} triangles: ${MOST_TRIANGLES} at most`);
      if ([m.width / b.width, m.depth / b.depth].some((k) => k > 2 || k < 0.5)) throw new Wrong(`${notes[0]}. Put its size or direction right first`);
      const agreed = b.places?.length ? b.places : [[b.x, b.z]], want = Array.isArray(a.places) && a.places.length ? a.places : agreed.map(([x, z, way], i) => ({ x, z, facing_deg: fin(way) ? way : turn(b.facing + i * 137.5) }));
      const far = want.find((q) => !fin(q?.x) || !fin(q?.z) || !agreed.some(([x, z]) => Math.hypot(x - q.x, z - q.z) <= 15));
      if (far) throw new Wrong(`(${far.x}, ${far.z}) is more than 15 m from any place the player agreed to`);
      // (put forward before and not answered: this one in its place. One that stands there already is shown
      // as it is now when the course is loaded again)
      const left = st.pending.filter((q) => !(q.change?.type === 'place_model' && q.change.model === p.id));
      if (left.length !== st.pending.length) { st.pending = left; writeStore(c, st); }
      const on = c.built().buildings, guessed = tidy(a.guessed, 120);
      const r = suggest(c, { by: who, note: `Modelled in Blender: ${b.what}`, changes: want.map((q) => ({
        type: 'place_model', model: p.id, x: q.x, z: q.z, facing_deg: fin(q.facing_deg) ? turn(q.facing_deg) : b.facing, ...(fin(q.size_percent) ? { size_percent: q.size_percent } : {}),
        ...(!ground && on.some((o) => buildingTest([o], 0)(q.x, q.z)) ? { replace_building: true } : {}),
        ...(a.outline ? { outline: a.outline } : {}),
        why: `Modelled in Blender from the photos.${guessed ? ` Guessed: ${guessed}` : ''}`, photos: [pictureId(b), ...(b.photos || [])], sure: b.sure,
      })) });
      if (!r.done.length && now.stands !== 'up') throw new Wrong(r.skipped.join('\n') || 'It couldn\'t be put forward');
      // (for the player's list: what it is and the hole it's by, not the file's name and metres)
      const s2 = readStore(c), mine = s2.pending.filter((q) => q.change?.type === 'place_model' && q.change.model === p.id);
      mine.forEach((q, i) => { q.text = `Put up ${b.what}${mine.length > 1 ? ` (${i + 1} of ${mine.length})` : ''}, ${r1(m.width)} x ${r1(m.depth)} m, ${nearHole(c, q)}`; });
      writeStore(c, s2);
      b.model = p.id; b.offered = new Date().toISOString();
      writeSurvey(c.sat, sv);
      const more = buildsNow(c, sv, readStore(c)).filter((q) => q.stands === 'to build').length;
      return [size, ...notes, r.done.length ? 'It waits for the player in the course editor (AI assistant tab, Waiting for you), with your picture. Nothing on the course has changed yet.' : 'It stands on the course already: the new one shows when the course is loaded again.', ...r.done, ...(r.done.length && r.skipped.length ? ['Left out:', ...r.skipped] : []), more ? `${more} more to build: model_next.` : 'That was the last one. Tell the player what waits for them.'].join('\n');
    },
    list_changes({ course: id }) {
      const st = readStore(open(id));
      const said = (ch) => `${ch.text}${ch.removed ? ' (the player took this out)' : ch.kept ? ' (the player kept this)' : ''}`;
      return JSON.stringify({ change_sets: st.sets.map(({ changes, lookWas, ...s }) => ({ ...s, changes: (changes || []).map(said) })), waiting_for_the_player: st.pending.map((p) => p.text) }, null, 1);
    },
    undo_changes({ course: id, id: setId }) {
      const r = undo(open(id), setId);
      return `Taken back: ${r.back.map((s) => `${s.id} (${s.note || 'no note'})`).join(', ')}. The course is as it was before ${r.to}.`;
    },
    log_cannot_build({ course: id, items }, who) {
      const c = open(id), n = addWishes(c.sat, items, who || 'an assistant');
      return `${n} added to the wish list${Array.isArray(items) && n < items.length ? ` (${items.length - n} were there already, or empty)` : ''}. get_wish_list writes it out for the player.`;
    },
    tick_wishes({ course: id, done }) {
      const c = open(id), list = (Array.isArray(done) ? done : []).map((t) => tidy(t, 300)).filter(Boolean), sv = readSurvey(c.sat), low = new Set(list.map((t) => t.toLowerCase()));
      const n = dropWishes(c.sat, list), notes = sv ? sv.notes.filter((q) => !low.has(q.text.toLowerCase())) : [], m = sv ? sv.notes.length - notes.length : 0;
      if (m) { sv.notes = notes; writeSurvey(c.sat, sv); }
      if (!n && !m) throw new Wrong('None of those is on the wish list: give the words as get_wish_list has them');
      return `${n + m} taken off.`;
    },
    get_wish_list({ course: id }) {
      const c = open(id), w = wishlistText(c.sat, c.info, version);
      const notes = readSurvey(c.sat)?.notes || [];
      return [w.count ? w.parts.join('\n\n--- next message ---\n\n') : 'The wish list is empty.', ...(notes.length ? [`From the survey, left for the player to put right:\n${notes.map((n) => `- ${n.text}`).join('\n')}`] : []),
        ...(w.count || notes.length ? [`You can build most things now. Buildings, fences, walls, roads, bridges and the outlines of greens, fairways, bunkers, tees and ponds: edit_course (put_building, put_line, put_bridge, set_shape). Anything else that stands on the course, and dead or unusual trees: suggest_models, then model it in Blender. tick_wishes takes off what is done.`] : [])].join('\n\n');
    },
    put_course_in_game({ course: id }) {
      open(id);
      const r = exportToGame(id);
      if (r?.error) throw new Wrong(r.error);
      return 'Started. It takes several minutes: game_export_status says how it is going.';
    },
    game_export_status() { return JSON.stringify(exportState()); },
    // (a course with no holes on the map, mapped from its photo: lib/mapping.js)
    ...mapTools({ dir: coursesDir, Wrong, load, fetchPhoto, log }),
  };
  const tools = [...TOOLS, ...MAP_TOOLS, ...(exportToGame && exportState ? GAME_TOOLS : [])];
  const listed = tools.map(({ read, destructive, open: world, ...t }) => ({ ...t, annotations: { title: t.title, readOnlyHint: !!read, destructiveHint: !!destructive, openWorldHint: !!world } }));

  // A tool called: the MCP result ({ content, isError? })
  async function call(name, args, who) {
    if (!tools.some((t) => t.name === name)) return null;
    try {
      const r = await run[name](args && typeof args === 'object' ? args : {}, who);
      return typeof r === 'string' ? { content: [{ type: 'text', text: r }] } : { content: [{ type: 'text', text: r.text }, ...r.images] };
    } catch (err) {
      if (!(err instanceof Wrong)) log(`${name}: ${err.stack || err.message}`);
      return { content: [{ type: 'text', text: err instanceof Wrong ? err.message : `That failed: ${err.message}` }], isError: true };
    }
  }

  // One JSON-RPC message in: the reply, or null when it wants none (a notification, a reply of the
  // client's). session: an object that lasts as long as the connection, where there is one.
  async function handle(msg, session = {}) {
    if (!msg || typeof msg !== 'object' || Array.isArray(msg) || msg.jsonrpc !== '2.0') return { jsonrpc: '2.0', id: null, error: { code: -32600, message: 'Not a JSON-RPC 2.0 message' } };
    if (typeof msg.method !== 'string' || msg.id === undefined || msg.id === null) return null;
    const ok = (result) => ({ jsonrpc: '2.0', id: msg.id, result }), bad = (code, message, data) => ({ jsonrpc: '2.0', id: msg.id, error: { code, message, ...(data ? { data } : {}) } });
    const p = msg.params && typeof msg.params === 'object' ? msg.params : {};
    // (a revision with no handshake names itself on every request)
    const asked = p._meta?.['io.modelcontextprotocol/protocolVersion'];
    if (asked && !MCP_VERSIONS.includes(asked)) return bad(-32022, 'Unsupported protocol version', { supported: MCP_VERSIONS, requested: asked });
    switch (msg.method) {
      case 'initialize':
        if (p.clientInfo?.name) session.client = String(p.clientInfo.name).slice(0, 60);
        return ok({ protocolVersion: MCP_VERSIONS.includes(p.protocolVersion) ? p.protocolVersion : MCP_VERSIONS[0], capabilities: { tools: { listChanged: false } }, serverInfo: { name: 'bigsplashgolf-courses', title: 'Big Splash Golf courses', version: version || '0' }, instructions: INSTRUCTIONS });
      case 'ping': return ok({});
      case 'tools/list': return ok({ tools: listed });
      case 'tools/call': {
        if (typeof p.name !== 'string') return bad(-32602, 'Missing tool name');
        const r = await call(p.name, p.arguments, session.client);
        return r ? ok(r) : bad(-32602, `Unknown tool: ${p.name}`);
      }
      default: return bad(-32601, `Method not found: ${msg.method}`);
    }
  }
  return { handle, call, tools: listed, editors };
}

// ------------------------------------------------------------------ a picture from the web

// Addresses on this computer or its own network are never fetched for an assistant
const privateHost = (h) => {
  const host = h.replace(/^\[|\]$/g, '').toLowerCase();
  if (host === 'localhost' || host.endsWith('.localhost') || host.endsWith('.local') || host.endsWith('.internal')) return true;
  if (net.isIPv4(host)) { const [a, b] = host.split('.').map(Number); return a === 10 || a === 127 || a === 0 || (a === 169 && b === 254) || (a === 172 && b >= 16 && b <= 31) || (a === 192 && b === 168) || a >= 224; }
  if (net.isIPv6(host)) return host === '::1' || host === '::' || /^(fc|fd|fe8|fe9|fea|feb|::ffff:)/.test(host);
  return false;
};
export async function fetchPicture(address) {
  let url = address;
  for (let hop = 0; hop < 4; hop++) {
    let u;
    try { u = new URL(url); } catch { throw new Wrong('That isn\'t a web address'); }
    if (u.protocol !== 'https:' && u.protocol !== 'http:') throw new Wrong('Only http and https addresses');
    // (nor a name that resolves to one)
    const ips = net.isIP(u.hostname.replace(/^\[|\]$/g, '')) ? [] : await dns.lookup(u.hostname, { all: true }).catch(() => []);
    if (privateHost(u.hostname) || ips.some((a) => privateHost(a.address))) throw new Wrong('That address is on this computer or its network: only pictures on the web');
    let res;
    try { res = await fetch(u, { redirect: 'manual', headers: { 'User-Agent': 'Big Splash Golf (open-source golf simulator)', Accept: 'image/jpeg,image/png' }, signal: AbortSignal.timeout(30000) }); } catch (err) { throw new Wrong(`The picture couldn't be fetched (${err.message})`); }
    if (res.status >= 300 && res.status < 400 && res.headers.get('location')) { url = new URL(res.headers.get('location'), u).href; continue; }
    if (!res.ok) throw new Wrong(`The picture couldn't be fetched (HTTP ${res.status})`);
    if (+res.headers.get('content-length') > 12e6) throw new Wrong('That picture is too large (12 MB at most)');
    const buf = Buffer.from(await res.arrayBuffer());
    if (buf.length > 12e6) throw new Wrong('That picture is too large (12 MB at most)');
    return buf;
  }
  throw new Wrong('Too many redirects');
}

// ------------------------------------------------------------------ over HTTP

// POST /mcp on the helper. From this computer only: the helper listens on the whole network for
// the game on another PC, and these tools change courses.
const LOCAL = new Set(['127.0.0.1', '::1', '::ffff:127.0.0.1']);
const localName = (h) => /^(localhost|127\.0\.0\.1|\[::1\])(:\d+)?$/i.test(h || '');
export async function serveMcp(mcp, req, res, readBody) {
  const send = (code, body, headers = {}) => { res.writeHead(code, body === undefined ? headers : { 'Content-Type': 'application/json', ...headers }); res.end(body === undefined ? undefined : JSON.stringify(body)); };
  const refuse = (code, message) => send(code, { jsonrpc: '2.0', id: null, error: { code: -32600, message } });
  if (!LOCAL.has(req.socket.remoteAddress) || !localName(req.headers.host)) return refuse(403, 'Only from this computer');
  const origin = req.headers.origin;
  if (origin) { let h = ''; try { h = new URL(origin).host; } catch { /* not one */ } if (!localName(h)) return refuse(403, 'Only from this computer'); }
  if (req.method !== 'POST') return send(405, undefined, { Allow: 'POST' });
  const v = req.headers['mcp-protocol-version'];
  if (v && !MCP_VERSIONS.includes(v)) return send(400, { jsonrpc: '2.0', id: null, error: { code: -32022, message: 'Unsupported protocol version', data: { supported: MCP_VERSIONS, requested: v } } });
  let msg;
  try { msg = await readBody(req, 2e6); } catch { return send(400, { jsonrpc: '2.0', id: null, error: { code: -32700, message: 'Parse error' } }); }
  // (no sessions: the client's name, for the change sets' "by", rides on its user agent)
  const reply = await mcp.handle(msg, { client: String(req.headers['user-agent'] || '').split(/[\s/]/)[0].slice(0, 60) });
  return reply ? send(200, reply) : send(202);
}
