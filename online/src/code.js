// What opens an account: a token the game works out from the player's sync code (OTGOnlineBackup.cpp). The
// code itself is never sent here, and nor is the key it makes, which the players, rounds and range games
// are locked with. Lost, neither can be got back from what's kept.

// As sent: 32 bytes in hex. null: it can't be one
export const readToken = v => typeof v === 'string' && /^[0-9a-f]{64}$/.test(v) ? v : null;

// What the database keeps. A plain hash will do: a code is 100 random bits, not guessable as a password is
export async function hashToken(token) {
  const h = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(token));
  return Array.from(new Uint8Array(h), b => b.toString(16).padStart(2, '0')).join('');
}
