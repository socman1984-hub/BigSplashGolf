// The Unreal game's folder in the player's Documents (courses, mods and the rest). New players get
// Documents\Big Splash Golf; anyone who has the folder from before the game's name changed keeps
// using that one. The game picks it the same way (OTGFolders.h).
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

export function gameFolder(home = process.env.USERPROFILE || os.homedir()) {
  const docs = path.join(home, 'Documents'), old = path.join(docs, 'OpenTeeGolf');
  try { if (fs.statSync(old).isDirectory()) return old; } catch { /* a new player */ }
  return path.join(docs, 'Big Splash Golf');
}
