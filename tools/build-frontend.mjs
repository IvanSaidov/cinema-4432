// Optional single-file distribution for the Apache test stand.
import {readFileSync, writeFileSync, mkdirSync} from 'node:fs';
const root = new URL('../frontend/', import.meta.url);
const read = (file, encoding = 'utf8') => readFileSync(new URL(file, root), encoding);
const scripts = [];
const html = read('index.html')
  .replace(/<link rel="stylesheet" href="([\w.-]+)">/g, (_, file) => {
    const css = read(file).replace(/url\("([\w-]+\.webp)"\)/g,
      (_, asset) => 'url("data:image/webp;base64,' + read(asset, 'base64') + '")');
    return '<style>\n' + css + '</style>';
  })
  .replace(/<script defer src="([\w./-]+)"><\/script>/g, (_, file) => {
    scripts.push('<script>\n' + read(file) + '</script>');
    return '';
  })
  .replace('</body>', () => scripts.join('\n') + '\n</body>');
mkdirSync(new URL('dist/', root), {recursive:true});
writeFileSync(new URL('dist/cinema-team-frontend.html', root), html);
console.log('frontend/dist/cinema-team-frontend.html');
