// Playwright only. Intercept the local build in memory so production
// modules never ship with debug handles or a test clock.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {pathToFileURL} = require('node:url');
const root = path.resolve(__dirname, '../../../build/roost');
const origin = 'http://localhost:8049/';
const types = {mjs:'text/javascript', css:'text/css', html:'text/html', wasm:'application/wasm'};
const errors = [];

async function open(browser, options, query) {
  const page = await browser.newPage(options);
  page.on('pageerror', e => errors.push(e.message));
  page.on('console', m => {
    if (m.type() === 'error' || m.text().includes('INVALID_')) errors.push(m.text());
  });
  const offline = query === 'offline';
  if (!offline) {
    await page.route(origin+'**', async route => {
      const file = new URL(route.request().url()).pathname.slice(1) || 'index.html';
      if (!/^[\w.-]+\.(mjs|css|html|wasm)$/.test(file)) return route.abort();
      let body = fs.readFileSync(path.join(root, file));
      if (file === 'game.mjs') {
        body = body.toString().replace('start(route);', `start(route);
          window.test = {s, game, renderer, audio, tick, draw, record, camera, start, bench, action, refresh, landings};
          window.advance = n => {
            for(let i=0;i<n&&!s.finished;i++)tick(s.input.sample(s,1/60));
            draw(0,performance.now());
          };`);
      }
      await route.fulfill({body, contentType:types[file.split('.').pop()]});
    });
    await page.addInitScript(() => {
      const queue = [];
      window.requestAnimationFrame = fn => queue.push(fn);
      let now = 0;
      window.frame = (ms = 18) => {
        now = Math.max(now, performance.now()) + ms;
        queue.splice(0).forEach(f => f(now));
      };
      Object.defineProperty(navigator, 'getGamepads', {value:()=>window.pads || []});
    });
  }
  await page.goto(offline ? pathToFileURL(path.join(root, 'Roost-RC.html')).href : origin+query);
  await page.waitForFunction(()=>document.body.dataset.ready, null, {polling:100,timeout:45000});
  return page;
}

async function glOK(page) {
  assert.equal(await page.evaluate(()=>document.querySelector('#view').getContext('webgl2').getError()), 0);
  assert.deepEqual(errors, []);
}

module.exports = {open, glOK, errors};
