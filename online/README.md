# Online backup (server)

The server for Big Splash Golf's **optional** online backup: a player who turns it on has their
players, club bags, rounds and range games kept here, and on every PC they enter their sync code on.
A [Cloudflare Worker](https://developers.cloudflare.com/workers/) with a D1 (SQLite) database.

**Live since 26 December 2026** at `https://api.bigsplashgolf.com`, and in the game since 0.46.1, off by default while it's tested. The game's side
is `OTGOnlineBackup.cpp` in `unreal/`. To try it with a server on this PC, run it (below) and start the game with
`-onlinebackup=http://127.0.0.1:8791`. GPL-3.0-or-later, as the course helper.

## Run it on this PC

Node 22 or newer. In this folder:

    npm install
    npm test          # the real config and migrations, in Cloudflare's local runtime
    npm run db        # make the local database (once, and after a new migration)
    npm run dev       # http://127.0.0.1:8791

Nothing here goes online. The local database is in `.wrangler/`.

The game's own tests need the editor build and start this server themselves: `test/game_sync.py` (two
copies syncing, and no names in the database), `test/game_page.py` (the page), `test/game_round.py`
(real rounds), `test/game_course.py` (courses) and `test/game_upgrade.py` (a PC from before format 2). Set `BACKUP_TEST_PORT` to run them at the same time.

## What can be read here, and what can't

The game locks players, rounds, range games and courses before sending them (AES-256-GCM, `OTGBackupLock.cpp`), and
a push of one that isn't locked is refused. The sync code never comes here:

- The game makes the code (100 random bits), and from it a **token**, to know the account by, and a
  **key**. Neither gives away the other, or the code. Only the token is sent, and only its hash kept.
- What locks the data is the account's own random key. It's kept here as the account's **box**: locked with
  the code's key, for the player's other PCs. A new code makes a new token and box, and the data stays as it is.
- Readable: each thing's `kind`, `key` and time, bags, and `round_results`. None has a player's name in it;
  players go by a random id.
- **No course is named here**, in words or by its number on the map, and a key that says more is refused. A round's
  key is its time and 32 hex digits, a course's just the digits: scrambled with the account's key, so nobody
  else can try names against them. The name itself is inside what's locked.
- `round_results.course` is a number too, but the same for everyone (`CourseNumber`, SHA-256 of the course's
  place on the map), so rounds on one course can be put together for leaderboards. It doesn't say which course.
  Someone who works it out for a course they know can find that course's rounds: the numbers on the map are public.

So a lost code can't be got round, by anyone. `test/lock.js` is the same lock written apart from the game's.

## The calls

JSON both ways. All but the first want `Authorization: Bearer <token>`; an error is
`{ error, message }`.

| Call | What it does |
|---|---|
| `POST /v1/account` | A new account, from `{ token, box }`: `{ account }` |
| `GET /v1/account` | Is this token right, and how much is kept: `{ account, created, rev, box, items, bytes }` |
| `DELETE /v1/account` | Everything of theirs, gone |
| `POST /v1/account/code` | A new code's `{ token, box }`; the old one stops working |
| `POST /v1/push` | Save or delete up to 10 items: `{ from, rev, items: [{ kind, key, saved }] }` |
| `GET /v1/changes?since=N` | What changed after N, oldest first: `{ items, next, more, kinds, format }` (`kinds`: what this server takes; `format`: how things are kept, 2. The game sends nothing to a server with another) |

An item: `{ kind, key, changed, data }`, or `{ kind, key, changed, deleted: true }`. `kind` is `player`,
`bag`, `round`, `game` or `course`; `key` the profile's id, or for a round and a course the scrambled one above
(`WireKey` in `OTGOnlineBackup.cpp`); `changed` ms since 1970
(UTC); `data` the game's own bytes in base64, locked
but for a bag. A round also has a `result` (see `src/check.js`): the
course, tees, format, scores, and whether it had gimmes, auto-putt or club boost.
A round's data is its file's name (2 bytes of its length, then UTF-8) and the file.
A course's is what it's made of, as in a shared `.otgcourse` file (its design,
shapes, trees and settings, not its photos or heights - nor the heights of a course built on the player's own
lidar, which a shared file has but which are too big for an item here), zipped: 4 bytes of its full length, then zlib.

## How the game should sync

1. **Pull** from its last `next` until `more` is false, and only then **push** its own changes.
2. The newer `changed` wins. Changing something it has pulled, the game dates it at least 1 ms after the
   copy it had, so a PC whose clock is slow still wins with a real change.
3. `saved: false` isn't an error: the server has the same thing already, or a newer one the next pull
   brings.
4. After a push, if `from` is the number it last pulled to, it can carry on from `rev`: nothing but its
   own changes came between.
5. Wrong code (401): stop and say so. **Never delete anything on the PC because of it.** The account
   may have been deleted from another PC.
6. A course from another PC is never put in place, or over the one here, by itself: building it is a big
   download, so the player presses Build. Changed on two PCs, or never the same to begin with, the player
   says which one to keep. Deleting a course from a PC leaves the online one.
7. Full or too big (413), too fast (429), out of room (503), or no connection: keep the change and try again later.

"Download my data" needs no call of its own: `changes?since=0` is all of it, and the game unlocks it.

## The website's My golf page

`docs/my-golf.html` shows a player their own backup in a browser: scores and trends, rounds with scorecards,
clubs, range games, and each hole's shots on a map. It asks for `/v1/changes` as the game does and unlocks it
there, so only the token is sent. It can't save, change or delete: the server lets the site read those two
calls (`siteReading` in `src/worker.js`) and refuses browsers anything else. The page's Content-Security-Policy
lets it reach nothing but this server.

- `docs/my-golf/round.js` reads a round's file, so a new version in `OTGHistory.cpp` needs it changed too.
  `numbers.js` works things out as the game's history pages do.
- `node --test test/page.test.js` reads rounds the game made (`test/rounds`) and compares every shot with the
  game's own export.
- With the server running on this PC, `node test/page_browser.js http://127.0.0.1:8787 pictures` tries the
  page in Edge or Chrome at phone, tablet and desktop sizes, and `node test/page_site.js http://127.0.0.1:8787`
  makes a made-up account and serves the page to look at.

## For later

`round_results` has each round's scores in columns, for leaderboards and stats. Nothing reads it, and
nothing in it is public: a leaderboard has to be something a player joins separately. An account's `id`
stays the same when its code changes, so a public name or a sign-in can be tied to it.

## The live server

- `npx wrangler login --device` once per PC, then `npx wrangler deploy` puts this folder's server up. A new
  migration first: `npx wrangler d1 migrations apply DB --remote`.
- `node test/live.js` tries it with two made-up accounts and deletes them. `node test/live.js limits` checks
  that asking too often is refused. Cloudflare counts roughly: a quick burst gets some way past the numbers in
  `wrangler.jsonc` before it's stopped.
- The database is on the free plan: 500 MB. `LIMITS` in `src/check.js` lets an account keep 20 MB, stops new
  accounts when the database passes 400 MB and anything new at 470 MB (`no-room`, which the game explains), so
  one that fills up never stops anyone reading or deleting. The paid plan's databases are 10 GB: raise them then.
  How big it is: `npx wrangler d1 info DB`.
- A deleted account can still be in Cloudflare's own database history (Time Travel) for 7 days on the free
  plan, 30 on the paid one. The privacy page says so.

The game has the address (`DefaultServer` in `OTGOnlineBackup.cpp`): its add-on is off until a player turns it on, on the
Add-ons page or when the game asks them about it (from 0.47.0). The privacy page has to be up before a build with it goes to anyone. `-onlinebackup=none`
starts the game without it.
