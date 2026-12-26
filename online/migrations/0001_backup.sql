-- An account: a permanent id, and the hash of the token its sync code makes (never the
-- code). box: the account's key, locked with the code, for the player's other PCs; no use without it. A public name or a sign-in can
-- hang off the id later. rev counts the account's changes: each saved item gets the next one, so a PC
-- asks for "everything after the last one I have".
CREATE TABLE accounts (
  id TEXT PRIMARY KEY,
  token_hash TEXT NOT NULL UNIQUE,
  box TEXT NOT NULL,
  created INTEGER NOT NULL,
  rev INTEGER NOT NULL DEFAULT 0
) WITHOUT ROWID;

-- What's backed up, one row each: a player, a bag, a round, a range game. data is the game's own bytes,
-- locked by the game but for a bag (it names nobody); a deleted item stays as a row without any, so other PCs delete theirs too.
CREATE TABLE items (
  account TEXT NOT NULL REFERENCES accounts(id) ON DELETE CASCADE,
  kind TEXT NOT NULL,
  key TEXT NOT NULL,
  rev INTEGER NOT NULL,
  changed INTEGER NOT NULL,          -- ms since 1970, by the PC that changed it, never later than when it arrived
  deleted INTEGER NOT NULL DEFAULT 0,
  size INTEGER NOT NULL,
  data BLOB,
  PRIMARY KEY (account, kind, key)
);
CREATE UNIQUE INDEX items_by_rev ON items (account, rev);

-- A round's result for each of its players, for leaderboards and stats later (nothing shows it yet).
-- No names: those are only inside the round itself.
CREATE TABLE round_results (
  account TEXT NOT NULL REFERENCES accounts(id) ON DELETE CASCADE,
  round TEXT NOT NULL,               -- (the item's key)
  seat INTEGER NOT NULL,             -- (which of the round's players)
  player TEXT NOT NULL,              -- (their profile id; '' a guest)
  course TEXT NOT NULL,
  course_name TEXT NOT NULL,
  started INTEGER NOT NULL,          -- (ms since 1970)
  tee TEXT NOT NULL,
  format TEXT NOT NULL,
  holes INTEGER NOT NULL,            -- (played)
  strokes INTEGER NOT NULL,
  par INTEGER NOT NULL,              -- (of the holes played)
  handicap REAL NOT NULL,
  finished INTEGER NOT NULL,
  gimmes INTEGER NOT NULL,
  auto_putt INTEGER NOT NULL,
  boost INTEGER NOT NULL,
  PRIMARY KEY (account, round, seat)
) WITHOUT ROWID;
