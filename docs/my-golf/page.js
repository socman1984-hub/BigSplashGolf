// The My golf page: a player's sync code in, their own backup shown. It only reads (open.js), and what it shows
// is worked out here in the browser (round.js, numbers.js). The code is never kept: only what's made from it is,
// until the tab closes, or on this device if they tick for it.
import { tidy, passOf, readBackup, toBase64, fromBase64, canOpen } from './open.js';
import { decodeRound, SENT } from './round.js';
import { rowsOf, totals, clubsOf, notes, gains, toPar18, clubName, clubOrder, isPutt, shotSent } from './numbers.js';
import { h, dropdown, units, date, shortDate, time, plural, toPar, signed, pct, leftRight, lineChart, legend, bars, parts, table } from './draw.js';
import { readCourse, holeView, resultWords } from './hole.js';

const $ = id => document.getElementById(id);
const SERVER = document.querySelector('meta[name=backup]').content;
const KEPT = 'bsg.golf';

let data = null, view = null, picks = null, open = null;

// ------------------------------------------------------------------ in and out

const stores = () => [() => sessionStorage, () => localStorage].flatMap(s => { try { return [s()]; } catch { return []; } });
function kept() {
  for (const s of stores()) {
    try {
      const { token, codeKey } = JSON.parse(s.getItem(KEPT));
      const key = fromBase64(codeKey);
      if (/^[0-9a-f]{64}$/.test(token) && key.length === 32) return { token, codeKey: key };
    } catch { /* nothing there */ }
  }
  return null;
}
function keep(pass, always) {
  try { (always ? localStorage : sessionStorage).setItem(KEPT, JSON.stringify({ token: pass.token, codeKey: toBase64(pass.codeKey) })); } catch { /* not allowed here: asked again next time */ }
}
const forget = () => stores().forEach(s => { try { s.removeItem(KEPT); } catch { /* not there */ } });

function say(words) { $('said').textContent = words; $('said').hidden = !words; }
function busy(words) {
  $('enter').disabled = !!words;
  $('working').textContent = words;
}

async function enter(pass, always) {
  say('');
  busy('Opening your backup…');
  $('again').hidden = true;
  try {
    const got = await readBackup(SERVER, pass, (n, of) => busy(`Opening your backup… ${n} of ${of}`));
    if (pass.fresh) keep(pass, always);
    await start(got);
  } catch (e) {
    if (!e.kind) console.error('The backup couldn’t be shown');   // (never what was in it)
    if (e.kind === 'code') forget();
    say(e.kind ? e.message : 'Something in your backup couldn’t be shown. Reload the page and try again.');
    // (kept from before, and it isn't the code that's wrong: no need to type it again)
    if (!pass.fresh && e.kind !== 'code') { $('again').hidden = false; $('again').onclick = () => enter(pass, always); }
  }
  busy('');
}

$('sign-in').addEventListener('submit', async e => {
  e.preventDefault();
  if (!canOpen()) return say('This browser is too old to open your backup. Update it, or use another one.');
  const code = tidy($('code').value);
  if (!code) return say('A sync code has 20 letters and numbers. Check it against the Online backup page in the game.');
  const pass = await passOf(code);
  await enter({ ...pass, fresh: true }, $('stay').checked);
});

function leave() {
  open?.stop();
  data = view = open = null;
  forget();
  $('golf').replaceChildren();
  $('golf').hidden = true;
  $('front').hidden = false;
  history.replaceState(null, '', location.pathname);
  scrollTo(0, 0);
  $('code').focus();
}

// ------------------------------------------------------------------ what's in the backup

async function start(got) {
  const rounds = [];
  let unread = got.unread;
  for (const r of got.rounds) {
    try { rounds.push(Object.assign(await decodeRound(r.bytes), { key: r.key.slice(-8) })); } catch { unread++; }
  }
  rounds.sort((a, b) => b.start - a.start);
  // everyone who's in it, by the name their profile has now; whoever has played most comes first
  const people = new Map();
  for (const R of rounds) for (const p of R.players) {
    if (!people.has(p.who)) people.set(p.who, { who: p.who, name: p.name, rounds: 0 });
    people.get(p.who).rounds++;
  }
  for (const p of got.players) if (p?.id) people.set(String(p.id), { who: String(p.id), name: String(p.name ?? ''), rounds: people.get(p.id)?.rounds ?? 0, handicap: Number(p.handicap) });
  data = { rounds, unread, bags: got.bags, games: got.games.filter(g => Array.isArray(g?.players)).sort((a, b) => String(b.when).localeCompare(String(a.when))), courses: got.courses, people: [...people.values()].sort((a, b) => b.rounds - a.rounds) };
  units.metric = !['US', 'GB', 'CA', 'IE'].includes(regionOf());
  picks = { who: data.people[0]?.who ?? '', course: '', when: 'all' };
  $('code').value = '';
  $('front').hidden = true;
  $('golf').hidden = false;
  show();
  scrollTo(0, 0);
}
function regionOf() { try { return new Intl.Locale(navigator.language).maximize().region; } catch { return 'US'; } }

// A course's shapes, by the id its rounds have (or its name): each one opened once, when it's first looked for
let opened = new Map();
async function courseOf(R) {
  const from = data;
  if (opened.from !== from) opened = Object.assign(new Map(), { from, next: 0 });
  const mine = opened;
  const find = () => mine.get(R.courseId) ?? [...mine.values()].find(c => c.name && c.name === R.course) ?? null;
  // (one at a time, so a phone never holds them all at once)
  mine.turn = (mine.turn ?? Promise.resolve()).then(async () => {
    while (!mine.has(R.courseId) && mine.next < from.courses.length) {
      try { const c = await readCourse(await from.courses[mine.next++]()); mine.set(c.id, c); } catch { /* one that can't be read */ }
    }
  });
  await mine.turn;
  return find();
}

// ------------------------------------------------------------------ the page

const VIEWS = [['overview', 'How I’m playing'], ['rounds', 'Rounds'], ['clubs', 'Clubs'], ['games', 'Range games']];
const WHEN = [['all', 'All time'], ['5', 'Last 5 rounds'], ['20', 'Last 20 rounds'], ['3m', 'Last 3 months'], ['12m', 'Last 12 months']];

function go(to) { history.pushState(null, '', to ? `#${to}` : location.pathname); show(); scrollTo(0, 0); }
addEventListener('popstate', () => { if (data) show(); });

function picked() {
  let rows = data.rows.filter(r => !picks.course || r.R.course === picks.course);
  if (/^\d+$/.test(picks.when)) rows = rows.slice(-picks.when);
  else if (picks.when !== 'all') { const d = new Date(); d.setMonth(d.getMonth() - parseInt(picks.when, 10)); rows = rows.filter(r => r.R.start >= +d); }
  return rows;
}

function show() {
  open?.stop();
  open = null;
  const at = location.hash.slice(1), round = data.rounds.find(R => `round-${R.key}` === at);
  view = VIEWS.some(v => v[0] === at) ? at : 'overview';
  data.rows = rowsOf(data.rounds, picks.who);
  if (!data.rows.some(r => r.R.course === picks.course)) picks.course = '';
  const again = change => v => { change(v); show(); };
  const head = h('div', { class: 'golf-head' },
    h('h1', {}, 'My golf ', h('span', { class: 'trial' }, 'Experimental')),
    h('button', { type: 'button', class: 'plain-link', on: { click: leave } }, 'Sign out'));
  const unread = data.unread > 0 && h('p', { class: 'small' }, `${plural(data.unread, 'thing')} in your backup couldn’t be read here. ${data.unread === 1 ? 'It' : 'They'} may be from a newer version of the game.`);
  const unitsPick = dropdown('Units', [['yd', 'Yards'], ['m', 'Meters']], units.metric ? 'm' : 'yd', again(v => { units.metric = v === 'm'; }));
  if (round) return $('golf').replaceChildren(head, roundPage(round, unitsPick));
  const courses = [...new Set(data.rows.map(r => r.R.course))].sort((a, b) => a.localeCompare(b));
  $('golf').replaceChildren(...[head,
    h('div', { class: 'picks' },
      dropdown('Show', VIEWS, view, v => go(v === 'overview' ? '' : v)),
      data.people.length > 1 && dropdown('Player', data.people.map(p => [p.who, p.name || 'No name']), picks.who, again(v => { picks.who = v; })),
      view !== 'games' && courses.length > 1 && dropdown('Course', [['', 'All courses'], ...courses.map(c => [c, c])], picks.course, again(v => { picks.course = v; })),
      view !== 'games' && data.rows.length > 1 && dropdown('When', WHEN, picks.when, again(v => { picks.when = v; })),
      unitsPick),
    unread,
    ...{ overview, rounds: roundList, clubs: clubPage, games: gamePage }[view]()].filter(Boolean));
}

const panel = (title, about, ...body) => h('section', { class: 'panel' }, h('h2', {}, title), about && h('p', { class: 'about' }, about), body);
const tile = (label, value, more) => h('div', { class: 'tile' }, h('span', {}, label), h('b', {}, value), more && h('small', {}, more));
const tiles = list => h('div', { class: 'tiles' }, list.filter(Boolean).map(t => tile(...t)));

function nothing() {
  if (!data.rounds.length) return [panel('No rounds yet', null, h('p', {}, 'Your backup opened, but there are no rounds in it. Play one with the online backup on, and it shows up here once the game has sent it.'))];
  return [panel('No rounds here', null, h('p', {}, 'There are no rounds for this player, course and time. Pick something else above.'))];
}

function overview() {
  const rows = picked();
  if (!rows.length) return nothing();
  const T = totals(rows), last = data.rows.at(-1), index = data.rows.findLast(r => r.index !== null)?.index ?? null, profile = data.people.find(p => p.who === picks.who);
  const out = [tiles([
    ['Index', index === null ? '–' : index.toFixed(1), index === null ? 'after 3 rounds of 9 holes or more' : 'from all your rounds'],
    Number.isFinite(profile?.handicap) && ['Handicap in the game', String(Math.round(profile.handicap * 10) / 10)],
    ['Rounds', String(T.rounds), plural(T.holes, 'hole')],
    ['Average', toPar(Math.round(T.average * 10) / 10), 'to par, for 18 holes'],
    T.best && ['Best 18', `${T.best.st.strokes} (${toPar(T.best.st.strokes - T.best.st.par)})`, T.best.R.course],
    T.fairwayChances && ['Fairways', pct(T.fairways, T.fairwayChances)],
    T.girChances && ['Greens', pct(T.gir, T.girChances), 'in regulation'],
    T.puttHoles && ['Putts', (T.putts * 18 / T.puttHoles).toFixed(1), 'for 18 holes'],
    T.scrambleChances && ['Scrambling', pct(T.scrambles, T.scrambleChances), 'par or better after a missed green'],
    T.sandChances && ['Sand saves', pct(T.sandSaves, T.sandChances)],
    T.longestDrive && ['Longest drive', units.distance(T.longestDrive)],
    T.longestPutt && ['Longest putt', units.short(T.longestPutt)],
  ])];
  const said = notes(rows, T, { par: v => toPar(Math.round(v * 10) / 10), pct, side: m => units.side(m), away: units.metric ? '5 m' : '5 yd' });
  if (said.length) out.push(panel('What stands out', null, h('ul', { class: 'said' }, said.map(s => h('li', {}, s)))));

  const xs = rows.map(r => shortDate(r.R.start)), of = f => rows.map(r => f(r.st));
  const five = v => v.map((x, i) => { const l = v.slice(Math.max(0, i - 4), i + 1).filter(y => y !== null); return l.length ? l.reduce((a, b) => a + b, 0) / l.length : null; });
  const par = of(toPar18), parWords = v => toPar(Math.round(v * 10) / 10);
  out.push(panel('Score to par', 'Each round scaled to 18 holes, so a nine counts the same. Tap the chart for a round’s numbers.',
    lineChart({ label: 'Score to par, round by round', xs, height: 240, least: 1, fmt: parWords, series: [
      { name: 'Round', values: par, cls: 's1', dots: true }, { name: 'Last five', values: five(par), cls: 's1' }, { name: 'Index', values: rows.map(r => r.index), cls: 's2' }] }),
    legend([['dot-key s1', 'Each round'], ['line-key s1', 'Average of the last five'], ['line-key s2', 'Index']]),
    h('p', { class: 'small' }, 'The index is worked out as a handicap is, from the best of your last 20 rounds on all courses, but against par and not a course rating.')));
  const small = (title, values, fmt, least) => h('section', { class: 'panel' }, h('h3', {}, title, h('b', {}, (v => (v === undefined ? '–' : fmt(v)))(values.findLast(v => v !== null)))),
    lineChart({ label: title, xs, height: 150, fmt, least, series: [{ name: 'Round', values, cls: 's1', dots: true }, { name: 'Last five', values: five(values), cls: 's1' }] }));
  const per = v => `${Math.round(v)}%`;
  out.push(h('div', { class: 'pair' },
    small('Putts a round', of(s => (s.puttHoles >= 9 ? s.putts * 18 / s.puttHoles : null)), v => String(Math.round(v)), 1),
    small('Greens in regulation', of(s => (s.girChances >= 9 ? 100 * s.gir / s.girChances : null)), per, 5),
    small('Fairways hit', of(s => (s.fairwayChances >= 4 ? 100 * s.fairways / s.fairwayChances : null)), per, 5),
    small(`Driving distance (${units.name})`, of(s => (s.drives ? units.value(s.driveSum / s.drives) : null)), v => String(Math.round(v)), 5)));

  const gain = (name, v) => ({ name, value: v, words: signed(v), cls: v >= 0 ? 'up' : 'down' });
  out.push(h('div', { class: 'pair' },
    T.sg && panel('Strokes gained', 'Against a tour player’s average from the same places, for 18 holes. Below zero is strokes lost.', bars([gain('Off the tee', T.sg.tee), gain('Approach', T.sg.approach), gain('Around the green', T.sg.short), gain('Putting', T.sg.putt)])),
    panel('Scoring by par', 'Strokes over par, for each hole.', bars(T.par.flatMap((x, i) => (x.holes ? [{ name: `Par ${i + 3}s`, value: x.over / x.holes, words: `${signed(x.over / x.holes)} (${plural(x.holes, 'hole')})`, cls: x.over <= 0 ? 'up' : 'down' }] : []))))));
  out.push(panel('Score mix', null, parts(['Eagles or better', 'Birdies', 'Pars', 'Bogeys', 'Doubles or worse'].map((name, i) => [name, T.mix[i], `m${i}`]))));
  if (T.putting.some(b => b.putts)) out.push(panel('Putting by distance', 'How often a putt from each distance went in. A tour player holes about 99% from 3 ft, 50% from 8 ft and 15% from 20 ft.',
    bars(T.putting.filter(b => b.putts).map(b => ({ name: b.name, value: 100 * b.made / b.putts, words: `${pct(b.made, b.putts)} (${b.made} of ${b.putts})` })), { min: 0, max: 100 })));
  out.push(h('p', { class: 'small' }, `Newest round: ${date(last.R.start)} at ${last.R.course}. This page doesn’t refresh by itself: reload it after a round.`));
  return out;
}

const marks = R => [R.autoPutt && 'Auto-putt', R.gimmes && 'Gimmes', R.boost && 'Club boost', R.online && 'Online', R.handicaps && 'Handicaps'].filter(Boolean);

function roundList() {
  const rows = picked();
  if (!rows.length) return nothing();
  return [h('ol', { class: 'rounds' }, rows.toReversed().map(({ R, p, st }) => h('li', {},
    h('a', { href: `#round-${R.key}`, on: { click: e => { e.preventDefault(); go(`round-${R.key}`); } } },
      h('span', { class: 'when' }, date(R.start)),
      h('b', {}, R.course),
      h('span', { class: 'score' }, h('strong', {}, String(st.strokes)), h('span', {}, toPar(st.strokes - st.par))),
      h('span', { class: 'more' }, [plural(st.holes, 'hole'), R.players[p].tee || R.tee ? `${R.players[p].tee || R.tee} tees` : '', R.formatName, st.puttHoles ? plural(st.putts, 'putt') : '', st.girChances ? `${st.gir} of ${st.girChances} greens` : '', R.finished ? '' : 'Not finished'].filter(Boolean).join(' · '))))))];
}

function clubPage() {
  const rows = picked();
  const clubs = clubsOf(rows), bag = data.bags.get(picks.who) ?? data.bags.get('all'), out = [];
  if (bag) out.push(panel('In the bag', null, h('p', {}, bag.map(c => c.trim()).filter(Boolean).sort((a, b) => clubOrder(a) - clubOrder(b)).map(clubName).join(', '))));
  if (!clubs.length) return [...out, panel('No full swings yet', null, h('p', {}, 'Clubs show here once you’ve hit two or more full swings with one, in the rounds picked above.'))];
  const V = m => units.value(m);
  out.push(panel('How far each club goes', `Full swings only, in ${units.metric ? 'meters' : 'yards'}. The bar is the average carry, and the line shows where about two thirds of your shots land.`,
    bars(clubs.map(c => ({ name: c.name, value: V(c.carry), lo: V(c.carry - c.spread), hi: V(c.carry + c.spread), words: `${Math.round(V(c.carry))} carry, ${Math.round(V(c.total))} total` })), { min: 0 })));
  const wide = Math.max(...clubs.map(c => Math.abs(V(c.offline)) + V(c.offlineSpread)));
  out.push(panel('Where each club misses', 'How far left or right of your aim each club finishes on average, with its spread. The middle line is straight.',
    bars(clubs.map(c => ({ name: c.name, value: V(c.offline), lo: V(c.offline - c.offlineSpread), hi: V(c.offline + c.offlineSpread), words: units.side(c.offline) })), { min: -wide, max: wide })));
  out.push(panel('Gaps', null, table('Gaps between clubs', ['Club', 'Shots', 'Carry', '±', 'Gap to next', 'Total', 'Longest', 'Left', 'Right'],
    clubs.map((c, i) => [c.name, String(c.shots), String(Math.round(V(c.carry))), String(Math.round(V(c.spread))), clubs[i + 1] ? String(Math.round(V(c.carry - clubs[i + 1].carry))).replace('-', '−') : '–', String(Math.round(V(c.total))), String(Math.round(V(c.longest))), pct(c.left, 1), pct(c.right, 1)]))));
  const cols = MONITOR_COLUMNS.filter(([k]) => clubs.some(c => c.monitor[k] !== null));
  if (cols.length) out.push(panel('Launch monitor averages', 'Only the numbers your launch monitor sent.', table('Launch monitor averages', ['Club', ...cols.map(c => c[1])],
    clubs.map(c => [c.name, ...cols.map(([k, , f]) => (c.monitor[k] === null ? '–' : f(c.monitor[k])))]))));
  return out;
}
const degrees = v => `${v < -0.05 ? '−' : ''}${Math.abs(v).toFixed(1)}°`;
const MONITOR_COLUMNS = [['ballSpeed', 'Ball speed', v => units.speed(v)], ['clubSpeed', 'Club speed', v => units.speed(v)], ['smash', 'Smash', v => v.toFixed(2)], ['launch', 'Launch', degrees], ['direction', 'Direction', leftRight],
  ['totalSpin', 'Spin (rpm)', v => Math.round(v).toLocaleString()], ['spinAxis', 'Spin axis', leftRight], ['attack', 'Attack', degrees], ['path', 'Path', leftRight], ['face', 'Face', leftRight], ['loft', 'Loft', degrees]];

function gamePage() {
  const name = data.people.find(p => p.who === picks.who)?.name;
  const mine = data.games.filter(g => g.players.some(p => p?.name === name));
  if (!mine.length) return [panel('No range games', null, h('p', {}, data.games.length ? 'This player hasn’t finished a range game yet. Pick someone else above.' : 'Finished games from the driving range show here, such as long drive and closest to the pin.'))];
  return [h('div', { class: 'games' }, mine.map(g => {
    const far = Number(g.shots) >= 0 && ['long', 'closest'].includes(g.kind);
    const best = p => (Number(p.bestM) >= 0 ? (g.kind === 'long' ? units.distance(Number(p.bestM)) : units.short(Number(p.bestM))) : 'None counted');
    return panel(String(g.title ?? 'Range game'), [date(Date.parse(`${String(g.when).slice(0, 19)}Z`)), g.describe, g.where].filter(Boolean).map(String).join(' · '),
      table(String(g.title ?? 'Range game'), ['Player', far ? 'Best' : 'Score'], g.players.map((p, i) => [`${String(p?.name ?? '')}${i === g.winner ? ' (won)' : ''}`, far ? best(p) : String(Number(p?.score) || 0)]), 'narrow'));
  }))];
}

// ------------------------------------------------------------------ one round

function roundPage(R, unitsPick) {
  let p = Math.max(0, R.players.findIndex(x => x.who === picks.who)), at = 0;
  const body = h('div', {});
  const draw = () => {
    open?.stop();
    const st = rowsOf([R], R.players[p].who)[0]?.st;
    const gained = new Map(gains(R, p).filter(g => g[1]).map(g => [g[1], g[3]]));
    body.replaceChildren(...[
      h('div', { class: 'picks' }, R.players.length > 1 && dropdown('Player', R.players.map((x, i) => [String(i), x.name || 'No name']), String(p), v => { p = +v; draw(); }), unitsPick),
      st ? tiles([
        ['Score', String(st.strokes), `${toPar(st.strokes - st.par)} through ${plural(st.holes, 'hole')}`],
        st.fairwayChances && ['Fairways', `${st.fairways} of ${st.fairwayChances}`],
        st.girChances && ['Greens', `${st.gir} of ${st.girChances}`],
        st.puttHoles && ['Putts', String(st.putts), st.threePutts ? plural(st.threePutts, 'three-putt') : ''],
        st.scrambleChances && ['Scrambling', `${st.scrambles} of ${st.scrambleChances}`],
        ['Penalties', String(st.penalties)],
        st.drives && ['Average drive', units.distance(st.driveSum / st.drives), `longest ${units.distance(st.longestDrive)}`],
        st.closest !== null && ['Closest approach', units.short(st.closest)],
        st.sg && ['Strokes gained', signed(st.sg.tee + st.sg.approach + st.sg.short + st.sg.putt), 'against a tour player'],
      ]) : h('p', {}, 'No holes finished.'),
      card(R, p),
      R.holes.length > 0 && shotsPanel(R, p, at, gained, v => { at = v; })].filter(Boolean));
  };
  draw();
  const weather = [R.weather, `${Math.round(units.metric ? R.tempC : R.tempC * 1.8 + 32)}°${units.metric ? 'C' : 'F'}`, `wind ${units.speed(R.windMph)}`].filter(Boolean).join(', ');
  return h('div', {},
    h('button', { type: 'button', class: 'plain-link back', on: { click: () => go('rounds') } }, '← All rounds'),
    h('h2', { class: 'round-title' }, R.course),
    h('p', { class: 'about' }, [`${date(R.start)}, ${time(R.start)}`, R.tee && `${R.tee} tees`, R.formatName, weather, ...marks(R), R.finished ? '' : 'Not finished'].filter(Boolean).join(' · ')),
    body);
}

// Laid out as a printed card is: holes across, Out, In and Total in their own shaded columns. p: whose fairways,
// greens and putts are under their score
function card(R, p) {
  const holes = R.holes, nines = [];
  for (let a = 0; a < holes.length; a += 9) nines.push([a, Math.min(a + 9, holes.length)]);
  if (!nines.length) return null;
  const all = [0, holes.length], long = x => Math.round(units.value(x.length)), unit = units.metric ? 'meters' : 'yards';
  const add = (f, [a, b]) => holes.slice(a, b).reduce((n, H) => n + f(H), 0);
  const nineName = k => (nines.length === 1 ? 'Total' : ['Out', 'In'][k] ?? `Nine ${k + 1}`);
  const word = (sign, means) => h('span', { role: 'img', 'aria-label': means, title: means }, sign);
  const none = () => word('–', 'None');

  const had = (i, H) => H.scores[i]?.strokes >= 0;
  const strokes = (i, span) => (holes.slice(...span).some(H => had(i, H)) ? String(add(H => (had(i, H) ? H.scores[i].strokes : 0), span)) : '–');
  const against = (i, span) => (holes.slice(...span).some(H => had(i, H)) ? toPar(add(H => (had(i, H) ? H.scores[i].strokes - H.par : 0), span)) : '–');
  const marked = (i, H) => {
    if (!had(i, H)) return none();
    const d = H.scores[i].strokes - H.par, k = Math.max(-2, Math.min(2, d)) + 2;
    return h('span', { class: `mark ${['eagle', 'birdie', '', 'bogey', 'double'][k]}`, title: ['Eagle or better', 'Birdie', 'Par', 'Bogey', 'Double bogey or worse'][k] }, String(H.scores[i].strokes));
  };
  // (a hole a team played as one has no fairways, greens or putts of a player's own)
  const own = (H, what) => { const sc = H.scores[p]; return sc && sc.strokes >= 0 && !sc.shared && sc[what] >= 0 ? sc[what] : null; };
  const share = (what, hit) => span => { const of = holes.slice(...span).map(H => own(H, what)).filter(v => v !== null); return of.length ? `${of.filter(v => v === hit).length}/${of.length}` : '–'; };
  const any = what => holes.some(H => own(H, what) !== null);

  // each row: its name, what a hole has, what a span of holes adds up to, and its score to par
  const tee = R.players[p]?.tee || R.tee, teeColor = ['black', 'blue', 'white', 'gold', 'yellow', 'red', 'green', 'silver'].find(c => tee.toLowerCase().split(/\W+/).includes(c));
  const rows = [
    { cls: 'tee', swatch: teeColor, name: tee || (units.metric ? 'Meters' : 'Yards'), short: units.metric ? 'm' : 'Yds', hole: H => String(long(H)), sum: span => add(long, span).toLocaleString('en-US') },
    holes.some(H => H.index > 0) && { cls: 'index', name: 'Handicap', short: 'Hcp', hole: H => (H.index > 0 ? String(H.index) : ''), sum: () => '' },
    { cls: 'par', name: 'Par', hole: H => String(H.par), sum: span => String(add(H => H.par, span)) },
  ];
  R.players.forEach((who, i) => {
    rows.push({ cls: `player${i === p ? ' chosen' : ''}`, name: who.name || 'Score', hole: H => marked(i, H), sum: span => strokes(i, span), toPar: span => against(i, span) });
    if (i !== p) return;
    if (any('fairway')) rows.push({ cls: 'stat', name: 'Fairways', short: 'Fwy', hole: H => { const v = own(H, 'fairway'); return v === null ? '' : v === 0 ? word('✓', 'Hit') : v === 1 ? word('←', 'Missed left') : word('→', 'Missed right'); }, sum: share('fairway', 0) });
    if (any('gir')) rows.push({ cls: 'stat', name: 'Greens', short: 'Grn', hole: H => { const v = own(H, 'gir'); return v === null ? '' : v === 1 ? word('✓', 'Hit') : word('·', 'Missed'); }, sum: share('gir', 1) });
    if (any('putts')) rows.push({ cls: 'stat', name: 'Putts', hole: H => String(own(H, 'putts') ?? ''), sum: span => String(add(H => own(H, 'putts') ?? 0, span)) });
  });

  const ofHole = H => ({ head: String(H.number), cell: r => r.hole(H) });
  const ofSum = (head, span, cls = 'sum') => ({ head, cls, cell: r => r.sum(span) });
  const ofPar = { head: 'To par', cls: 'sum total to-par', cell: r => r.toPar?.(all) ?? '' };
  const grid = (caption, cls, cols, which = rows) => h('div', { class: `scroll ${cls}`, tabIndex: 0, role: 'region', 'aria-label': caption }, h('table', { class: 'card' },
    h('thead', {}, h('tr', {}, h('th', { scope: 'col' }, cols[0].cls ? '' : 'Hole'), cols.map(c => h('th', { scope: 'col', class: c.cls }, c.head)))),
    h('tbody', {}, which.map(r => h('tr', { class: r.cls }, h('th', { scope: 'row' }, r.swatch && h('i', { class: `swatch ${r.swatch}` }), r.short ? [h('span', { class: 'long' }, r.name), h('span', { class: 'short' }, r.short)] : r.name), cols.map(c => h('td', { class: c.cls }, c.cell(r))))))));
  const blank = { head: '', cell: () => '' };   // (a nine that wasn't finished keeps its width)
  const total = [ofSum('Total', all, 'sum total'), ofPar];
  const sums = nines.map((span, k) => ofSum(nineName(k), span));

  let grids;
  if (nines.length === 1) grids = [grid('Scorecard', '', [...holes.map(ofHole), ...total])];
  else {
    // (a phone has a nine to a table and the totals in one of their own, so it needn't scroll across eighteen holes)
    const narrow = nines.length === 2 ? 'nine' : '';
    grids = [
      nines.length === 2 && grid('Scorecard', 'eighteen', [...nines.flatMap(([a, b], k) => [...holes.slice(a, b).map(ofHole), sums[k]]), ...total]),
      ...nines.map(([a, b], k) => grid(`Scorecard, holes ${holes[a].number} to ${holes[b - 1].number}`, narrow, [...holes.slice(a, b).map(ofHole), ...Array(9 - (b - a)).fill(blank), sums[k]])),
      grid('Scorecard totals', `${narrow} totals`, [...sums, ...total], rows.filter(r => r.cls === 'par' || r.toPar))];
  }
  return h('section', { class: 'scorecard' },
    h('div', { class: 'card-head' }, h('h2', {}, 'Scorecard'),
      h('p', {}, [tee && `${tee} tees`, `Par ${add(H => H.par, all)}`, `${add(long, all).toLocaleString('en-US')} ${unit}`].filter(Boolean).join(' · '))),
    grids,
    h('ul', { class: 'card-key', 'aria-label': 'What the marks mean' }, [['eagle', 'Eagle or better'], ['birdie', 'Birdie'], ['bogey', 'Bogey'], ['double', 'Double or worse']].map(([cls, words]) => h('li', {}, h('i', { class: `mark ${cls}` }), words))));
}

function shotsPanel(R, p, at, gained, moved) {
  const body = h('div', { class: 'hole' });
  const draw = () => {
    open?.stop();
    const H = R.holes[at], shots = R.shots.filter(s => s.hole === at && s.player === p), sc = H.scores[p], facts = h('div', { class: 'facts', 'aria-live': 'polite' });
    const items = shots.map((s, i) => h('li', {}, h('button', { type: 'button', 'aria-pressed': 'false', on: { click: () => { mark(i); open.pick(i); } } },
      h('b', {}, String(s.stroke)),
      h('span', {}, isPutt(s) ? 'Putt' : clubName(s.club) || 'Shot', h('small', {}, isPutt(s) ? `from ${units.short(s.fromPin)}` : `${units.distance(s.total)}, ${units.side(s.offline)}`)),
      h('span', { class: 'to' }, resultWords(s), h('small', {}, s.end === 1 ? '' : s.penalty ? `+${s.penalty} penalty` : isPutt(s) || s.toPin < 25 ? `${units.short(s.toPin)} left` : `${units.distance(s.toPin)} left`)))));
    const mark = i => {
      items.forEach((el, k) => el.firstChild.setAttribute('aria-pressed', String(k === i)));
      const s = shots[i];
      if (!s) return facts.replaceChildren(h('p', { class: 'small' }, 'No shots were saved for this hole.'));
      const list = [];
      if (!isPutt(s)) list.push(['Carry', units.distance(s.carry)], ['Total', units.distance(s.total)], ['Height', units.height(s.apex)], ['Offline', units.side(s.offline)]);
      if (gained.has(s)) list.push(['Strokes gained', signed(gained.get(s))]);
      for (const [k, name, f] of MONITOR_COLUMNS) if (shotSent(s, k) && (!isPutt(s) || k === 'ballSpeed')) list.push([name, f(s[k])]);
      if (s.sent & SENT.lmCarry && !isPutt(s)) list.push(['Raw carry', units.distance(s.lmCarry / 1.09361)]);
      facts.replaceChildren(h('h4', {}, `Shot ${s.stroke}: ${isPutt(s) ? 'putt' : clubName(s.club)}`), h('dl', {}, list.map(([a, b]) => h('div', {}, h('dt', {}, a), h('dd', {}, b)))));
    };
    const step = d => { at += d; moved(at); draw(); };
    open = holeView(H, shots, courseOf(R), mark);
    body.replaceChildren(
      h('div', { class: 'picks' },
        dropdown('Hole', R.holes.map((x, i) => [String(i), `${x.number} (par ${x.par})`]), String(at), v => { at = +v; moved(at); draw(); }),
        h('button', { type: 'button', class: 'go plain', disabled: at === 0, on: { click: () => step(-1) } }, 'Previous'),
        h('button', { type: 'button', class: 'go plain', disabled: at === R.holes.length - 1, on: { click: () => step(1) } }, 'Next')),
      h('p', { class: 'about' }, [`Hole ${H.number}`, `par ${H.par}`, units.distance(H.length), sc?.strokes >= 0 ? `${sc.strokes} (${toPar(sc.strokes - H.par)})` : 'not finished', sc?.mulligans ? plural(sc.mulligans, 'mulligan') : ''].filter(Boolean).join(' · ')),
      h('div', { class: 'hole-grid' }, open.el, h('div', {}, h('ol', { class: 'shots' }, items), facts)));
    mark(0);
  };
  draw();
  return panel('Shots', 'Pick a hole to see its shots from above, or play them again.', body);
}

// ------------------------------------------------------------------ and off it goes

// (inside another site's page, a code could be typed into something that isn't this)
if (window.top !== window.self) say('Open this page by itself to use it.');
else {
  $('fields').disabled = false;
  const pass = kept();
  if (pass) enter(pass);
}
// (come back to with the back button after signing out, or on a borrowed phone: nothing left on it)
addEventListener('pageshow', e => { if (e.persisted && !kept()) location.reload(); });
