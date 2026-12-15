// Run from the repository root with Node 20+ and a Chromium browser.
import {readFile, writeFile, cp, mkdtemp, rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {pathToFileURL} from 'node:url';
import {execFile} from 'node:child_process';
import assert from 'node:assert/strict';

const browser = process.env.BROWSER_PATH || (process.platform === 'win32'
  ? String.raw`C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe` : 'chromium');
const root = await mkdtemp(join(tmpdir(), 'cinema-test-'));
try {
  const ui = join(root, 'ui');
  await cp(new URL('../../frontend/',import.meta.url), ui, {recursive:true});
  await cp(new URL('checks.js',import.meta.url), join(ui,'checks.js'));
  await cp(new URL('fixture.js',import.meta.url), join(ui,'fixture.js'));
  const index = join(ui, 'index.html');
  const html = await readFile(index, 'utf8');
  for (const mode of ['demo','cgi','legacy']) {
    if (mode === 'cgi') {
      const file = join(ui,'api.js');
      const api = await readFile(file,'utf8');
      await writeFile(file,api.replace(/^const demoMode = .*$/m,'const demoMode = false;'));
    }
    await writeFile(index,html.replace('</head>', '<script defer src="checks.js"></script></head>')
      .replace('<head>', '<head><script src="fixture.js"></script><script>legacy = ' + (mode === 'legacy') + ';</script>'));
    const args = [
      '--headless','--no-first-run','--disable-gpu','--disable-extensions','--run-all-compositor-stages-before-draw','--user-data-dir=' + join(root,mode),
      '--window-size=' + (mode === 'demo' ? '390,844' : '1366,900'),
      '--virtual-time-budget=18000','--dump-dom',pathToFileURL(index).href,
    ];
    // Some Windows builds keep the headless process open after dumping the complete DOM.
    const stdout = await new Promise((resolve, reject) => {
      const child = execFile(browser, args, {windowsHide:true, timeout:45000, maxBuffer:4000000},
        (error, output) => error ? reject(error) : resolve(output));
      if (process.platform !== 'win32') return;
      let html = '';
      child.stdout.setEncoding('utf8');
      child.stdout.on('data', chunk => {
        html += chunk;
        if (html.trimEnd().endsWith('</html>')) {
          resolve(html);
          child.kill();
        }
      });
    });
    const result = stdout.match(/data-outcome="([^"]+)"/)?.[1];
    assert.equal(result,'PASS', mode + ' ' + (result || stdout.slice(-900)));
    console.log('PASS', mode);
  }
} finally {
  await rm(root,{force:true,recursive:true,maxRetries:4,retryDelay:300});
}
