// Sync codes: the one thing that opens an account. 20 letters and digits (100 random bits), shown in
// fives: K7QMD-2XW9T-.... Without I, L, O and U, so none is misread; typed ones are forgiven.

const LETTERS = '0123456789ABCDEFGHJKMNPQRSTVWXYZ';
const LENGTH = 20;

export function newCode() {
  const bytes = crypto.getRandomValues(new Uint8Array(LENGTH));
  const all = Array.from(bytes, b => LETTERS[b & 31]).join('');
  return all.match(/.{5}/g).join('-');
}

// As typed -> its 20 characters, or null if it can't be one
export function tidyCode(text) {
  const t = String(text).toUpperCase().replace(/[\s-]/g, '').replace(/O/g, '0').replace(/[IL]/g, '1');
  return t.length === LENGTH && [...t].every(c => LETTERS.includes(c)) ? t : null;
}

// What the database keeps. A plain hash will do: 100 random bits can't be guessed at, as a password can
export async function hashCode(tidy) {
  const h = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(tidy));
  return Array.from(new Uint8Array(h), b => b.toString(16).padStart(2, '0')).join('');
}
