// Makes the mock-up's pictures: node design/course-sandbox/serve.mjs, then open
// http://localhost:8797/design/course-sandbox/scene.html in a browser. It draws the hole and saves
// art/*.jpg here. (The screens themselves, index.html, need no server.)
import http from 'node:http'; import fs from 'node:fs'; import path from 'node:path';
const root = process.cwd(), art = path.join(root, 'design/course-sandbox/art');
const types = { '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.jpg': 'image/jpeg', '.png': 'image/png', '.css': 'text/css' };
http.createServer((q, r) => {
  const u = new URL(q.url, 'http://x');
  if (q.method === 'POST' && u.pathname === '/save') {
    const name = path.basename(u.searchParams.get('name') || ''), b = [];
    q.on('data', (d) => b.push(d)).on('end', () => { if (name.endsWith('.jpg')) fs.writeFileSync(path.join(art, name), Buffer.concat(b)); else console.log(name, Buffer.concat(b).toString()); r.end('ok'); if (name === 'done') setTimeout(() => process.exit(0), 200); });
    return;
  }
  const f = path.join(root, decodeURIComponent(u.pathname));
  if (!f.startsWith(root) || !fs.existsSync(f) || fs.statSync(f).isDirectory()) { r.statusCode = 404; return r.end(); }
  r.setHeader('content-type', types[path.extname(f)] || 'application/octet-stream'); fs.createReadStream(f).pipe(r);
}).listen(8797, '127.0.0.1');
