// Tiny local server for dist/.
import { createServer } from 'node:http';
import { readFile } from 'node:fs/promises';
import { basename, extname } from 'node:path';

const types = { '.html': 'text/html', '.js': 'text/javascript', '.png': 'image/png' };
const port = process.env.PORT ?? 8080;
createServer(async (req, res) => {
  const name = basename(new URL(req.url, 'http://localhost').pathname) || 'index.html';
  try {
    const body = await readFile(new URL(`../dist/${name}`, import.meta.url));
    res.writeHead(200, { 'Content-Type': types[extname(name)] ?? 'application/octet-stream', 'Cache-Control': 'no-store' });
    res.end(body);
  } catch {
    res.writeHead(404).end('Not found');
  }
}).listen(port, '127.0.0.1', () => console.log(`Play at http://localhost:${port}`));
