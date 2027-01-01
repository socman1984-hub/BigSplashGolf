// The website's My golf page keeps its own copy of the game's clubs: one it lacks is left out of a player's numbers.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { clubName, clubOrder, clubsOf } from '../../docs/my-golf/numbers.js';
import { LIE } from '../../docs/my-golf/round.js';

const cpp = await readFile(new URL('../../unreal/OpenTeeGolf/Source/OpenTeeGolf/Private/Round/OTGClubs.cpp', import.meta.url), 'utf8');
const game = [...cpp.matchAll(/\{ TEXT\("(\w+)"\), TEXT\("([^"]+)"\), ([\d.]+), [^}]*EGroup::/g)].map(m => ({ code: m[1], name: m[2], carry: +m[3] / 1.09361 }));

test('every club in the game is on the page, by the same name, in the same order, with its numbers', () => {
  assert.ok(game.length >= 52);
  game.forEach((c, i) => {
    assert.equal(clubName(c.code), c.name);
    assert.equal(clubOrder(c.code), i, c.code);
    if (c.code === 'PT') return;
    const swing = carry => ({ player: 0, hole: 0, club: c.code, lie: LIE.tee, carry, total: carry, offline: 0, sent: 0 });
    const shown = carry => clubsOf([{ p: 0, R: { holes: [{ scores: [{}] }], shots: [swing(carry), swing(carry)] } }]);
    assert.equal(shown(c.carry * 0.61)[0]?.name, c.name);
    assert.equal(shown(c.carry * 0.59).length, 0, `${c.code}: a chip`);
  });
});
