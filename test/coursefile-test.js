// A shared course is checked before it's built (lib/coursecheck.js): what's wrong is refused, and what's right isn't.
// With folders given, every course in them must pass:  node test/coursefile-test.js "<a CourseSources folder>" ...
import fs from 'node:fs';
import path from 'node:path';
import { LIMITS, readShared } from '../lib/coursecheck.js';

let failed = 0;
const check = (ok, what) => { if (!ok) { console.log(`FAIL ${what}`); failed++; } };
const why = (text) => { try { readShared(text); return null; } catch (err) { return err.message; } };
const { base, cases, raw } = JSON.parse(fs.readFileSync(new URL('./coursefile.json', import.meta.url), 'utf8'));

function changed(where, change) {
  const j = structuredClone(base);
  if (!where.length) return JSON.stringify(j);
  const last = where.at(-1), at = where.slice(0, -1).reduce((o, k) => o[k], j);
  if (change.delete) delete at[last];
  else if (change.repeat) at[last] = typeof change.repeat[0] === 'string' ? change.repeat[0].repeat(change.repeat[1]) : Array(change.repeat[1]).fill(change.repeat[0]);
  else if (change.deep) at[last] = 'DEEP';
  else if (change.key) at[last].KEY = 1;
  else at[last] = change.set;
  return JSON.stringify(j).replace('"DEEP"', () => '['.repeat(change.deep) + ']'.repeat(change.deep)).replace('"KEY"', () => `"${change.key?.[0].repeat(change.key[1])}"`);
}
for (const [what, where, change, may] of cases) {
  const said = why(changed(where, change));
  check((said === null) === (may !== false), `${what}: ${said ?? 'let through'}`);
}
for (const [what, text] of raw) check(why(text), `${what}: let through`);
console.log(`ok   ${cases.length + raw.length} files tried`);

let t = Date.now();
check(/too much/.test(why(`{"a":[${'1,'.repeat(LIMITS.values)}1]}`)), 'too many values');
check(/too deep/.test(why('['.repeat(5_000_000))), 'nested five million deep');
check(/too big/.test(why(' '.repeat(LIMITS.bytes + 1))), 'too big');
check(Date.now() - t < 3000, `the huge ones took ${Date.now() - t} ms`);

let real = 0;
for (const dir of process.argv.slice(2)) for (const id of fs.readdirSync(dir)) {
  if (id.endsWith('.otgcourse')) { const said = why(fs.readFileSync(path.join(dir, id), 'utf8')); real++; check(!said, `${id}: ${said}`); continue; }
  const f = path.join(dir, id, `${id}.course.json`), rf = path.join(dir, id, `${id}.real.json`);
  if (!fs.existsSync(f) || !fs.existsSync(rf)) continue;
  const { grid, generated, ...r } = JSON.parse(fs.readFileSync(rf, 'utf8')), text = JSON.stringify({ course: JSON.parse(fs.readFileSync(f, 'utf8')), real: r });
  t = Date.now();
  const said = why(text);
  real++;
  check(!said, `${id}: ${said}`);
  check(Date.now() - t < 1000, `${id} took ${Date.now() - t} ms`);
}
if (real) console.log(`ok   ${real} real courses tried`);
process.exit(failed ? 1 : 0);
