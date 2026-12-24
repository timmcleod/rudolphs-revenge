// Assembles dist/. The ROM is inlined so index.html also works opened from disk.
import { copyFileSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { icon } from './icon.mjs';

mkdirSync('dist', { recursive: true });
for (const f of ['index.html', 'player.js']) copyFileSync(`web/${f}`, `dist/${f}`);
writeFileSync('dist/jsnes.min.js', readFileSync('node_modules/jsnes/dist/jsnes.min.js', 'utf8')
  .replace(/\/\/# sourceMappingURL=.*/, ''));
copyFileSync('node_modules/jsnes/LICENSE', 'dist/jsnes.LICENSE.txt');
copyFileSync('build/rudolph.nes', 'dist/rudolph.nes');
writeFileSync('dist/rom.js', `const ROM_BASE64 = '${readFileSync('build/rudolph.nes', 'base64')}';\n`);
writeFileSync('dist/favicon.png', icon('HEADPATCH'));
console.log('Web version: dist/index.html');
