// The names courses can't have (lib/blockednames.js), and that ordinary ones aren't caught: every course in the
// game's list of the world's keeps the name the map gives it, but for the ones on the list.
import fs from 'node:fs';
import zlib from 'node:zlib';
import { LIST, blockedName, suggestNames } from '../lib/blockednames.js';

let failed = 0;
const check = (ok, what) => { if (!ok) { console.log(`FAIL ${what}`); failed++; } };
const at = (k) => (k ? { osmType: { w: 'way', r: 'relation', n: 'node' }[k[0]], osmId: +k.slice(1) } : {});
const { cases } = JSON.parse(fs.readFileSync(new URL('./blockednames.json', import.meta.url), 'utf8'));
for (const [name, key, mapName, want] of cases) check(!!blockedName(name, { ...at(key), mapName }) === want, `"${name}" ${key} ${want ? 'should be blocked' : 'should be fine'}`);
console.log(`ok   ${cases.length} names tried`);

const { rows } = JSON.parse(zlib.gunzipSync(fs.readFileSync(new URL('../lib/world-courses.json.gz', import.meta.url))).toString('utf8'));
const caught = rows.filter((r) => r[4] && blockedName(r[4], { ...at(r[2] + r[3]), mapName: r[4] }));
const odd = caught.filter((r) => !LIST.courses[r[2] + r[3]] && !/\btpc\b|tournament player/i.test(r[4]));
check(!odd.length, `ordinary courses caught: ${odd.map((r) => r[4]).join(', ')}`);
for (const [k, c] of Object.entries(LIST.courses)) {
  for (const n of c.names) check(blockedName(n, { ...at(k), mapName: n }), `${n} (${k}) isn't caught`);
  check(suggestNames(at(k)).length === 4 && suggestNames(at(k))[0] === c.use, `${k}: names to offer`);
}
console.log(`ok   ${rows.length} courses' own names: ${caught.length} caught, every one on the list or a TPC`);
const town = suggestNames({ osmType: 'relation', osmId: 11504361, mapName: 'TPC Colorado', location: '2100 Tee Drive, Berthoud, Larimer County, Colorado' });
check(town[0] === 'Berthoud Fairways' && town.length === 4, `names from the town: ${town}`);
check(!suggestNames({ location: 'Pinehurst, North Carolina' }).some((n) => /pinehurst/i.test(n)), 'a town on the list offered');
process.exit(failed ? 1 : 0);
