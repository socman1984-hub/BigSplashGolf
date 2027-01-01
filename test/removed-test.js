// Buildings and roads taken out in the course editor stay out of the game.
import { keptBuildings, buildingKey } from '../public/js/buildingtypes.js';
import { keptRoads, roadKey, roadNetwork } from '../public/js/roads.js';

let failed = 0;
const check = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failed++; };

const box = (x, z) => ({ pts: [[x, z], [x + 10, z], [x + 10, z + 8], [x, z + 8]] });
const blds = [box(0, 0), box(-50.5, 20)];
check(keptBuildings(blds, { [buildingKey(blds[1])]: 'removed', [buildingKey(blds[0])]: 'barn' }).join() === [blds[0]].join(), 'a removed building is left out, a typed one kept');
check(keptBuildings(blds).length === 2 && keptBuildings(null).length === 0, 'nothing removed: all of them');

const roads = { yellowCentre: true, roads: [{ pts: [[0, 0], [5.5, -2.5], [10, 0]] }, { pts: [[0, 0], [10, 10]] }] };
check(roadKey(roads.roads[0]) === '0,0;6,-2;10,0', "a road's key rounds as the editor's does");
const kept = keptRoads(roads, [roadKey(roads.roads[0])]);
check(kept.roads.length === 1 && kept.roads[0] === roads.roads[1] && kept.yellowCentre, 'a removed road is left out');
check(keptRoads(null, ['x']) === null && keptRoads(roads, undefined) === roads, 'no roads, or none removed');
const reverse = { ...roads.roads[0], width: 7, lanes: 2, oneway: true, reverse: true };
const key = roadKey(reverse);
const network = roadNetwork({ ...kept, roads: [reverse, ...kept.roads] });
check(network.yellowCentre && network.roads[0].pts[0][0] === 10 && network.roads[0].lanes === 2 && network.roads[0].oneway, 'one-way points follow traffic, preserving lanes and paint');
check(roadKey(reverse) === key && network.roads[1].pts[0][0] === 0, 'traffic leaves editor keys and other roads alone');
check(roadNetwork(null).roads.length === 0 && roadNetwork(kept).roads.length === 1, 'no traffic on removed roads or empty maps');
process.exit(failed ? 1 : 0);
