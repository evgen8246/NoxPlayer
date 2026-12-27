const assert = require('node:assert/strict');
const { execFileSync, spawn } = require('node:child_process');
const { createHash, generateKeyPairSync } = require('node:crypto');
const fs = require('node:fs');
const http = require('node:http');
const path = require('node:path');

const [browserPath, playerPath, extensionSource, work] = process.argv.slice(2);
const extension = path.join(work, 'extension');
const manifestPath = path.join(extension, 'manifest.json');
fs.cpSync(extensionSource, extension, { recursive: true });
const publicKey = generateKeyPairSync('rsa', { modulusLength: 2048 }).publicKey.export({ type: 'spki', format: 'der' });
const manifest = JSON.parse(fs.readFileSync(manifestPath, 'utf8'));
manifest.key = publicKey.toString('base64');
fs.writeFileSync(manifestPath, JSON.stringify(manifest));
const id = createHash('sha256').update(publicKey).digest('hex').slice(0, 32)
  .replace(/./g, digit => String.fromCharCode(97 + parseInt(digit, 16)));
execFileSync(playerPath, ['--register-chrome-store', id], { timeout: 10000 });

const video = fs.readFileSync(path.join(work, 'browser-test.webm'));
const server = http.createServer((req, res) => {
  if (req.url === '/') {
    res.writeHead(200, { 'Content-Type': 'text/html' }).end('<video id="video" autoplay muted loop src="/video.webm"></video>');
  } else if (req.url === '/video.webm') {
    res.writeHead(200, { 'Content-Type': 'video/webm', 'Content-Length': video.length }).end(video);
  } else {
    res.writeHead(404).end();
  }
});

let browser;
let player;
async function run() {
  await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
  const origin = 'http://127.0.0.1:' + server.address().port;
  player = spawn(playerPath, [], { stdio: 'ignore' });
  player.on('error', error => console.error(error));
  const isYandex = path.basename(browserPath).toLowerCase() === 'browser.exe';
  browser = spawn(browserPath, [
    ...(isYandex ? ['--load-extension=' + extension] : []),

    '--headless=new', '--no-first-run', '--disable-gpu', '--remote-debugging-pipe',
    '--enable-unsafe-extension-debugging', '--autoplay-policy=no-user-gesture-required',
    '--user-data-dir=' + path.join(work, 'profile'), 'about:blank'
  ], { windowsHide: true, stdio: ['ignore', 'ignore', 'ignore', 'pipe', 'pipe'] });
  browser.on('error', error => console.error(error));
  browser.stdio[3].on('error', error => console.error(error));

  let sequence = 0;
  let buffered = '';
  const pending = new Map();
  browser.stdio[4].setEncoding('utf8');
  browser.stdio[4].on('data', chunk => {
    const frames = (buffered + chunk).split('\0');
    buffered = frames.pop();
    for (const frame of frames) {
      const message = JSON.parse(frame);
      pending.get(message.id)?.(message);
    }
  });
  function cdp(method, params, sessionId) {
    return new Promise((resolve, reject) => {
      const command = ++sequence;
      const timeout = setTimeout(() => {
        pending.delete(command);
        reject(new Error('Browser command timed out: ' + method));
      }, 25000);
      pending.set(command, response => {
        clearTimeout(timeout);
        pending.delete(command);
        if (response.error) reject(new Error(response.error.message));
        else resolve(response.result);
      });
      browser.stdio[3].write(JSON.stringify({ id: command, method, params, sessionId }) + '\0');
    });
  }
  async function openPage(url) {
    const { targetId } = await cdp('Target.createTarget', { url });
    const { sessionId } = await cdp('Target.attachToTarget', { targetId, flatten: true });
    const evaluate = async expression => {
      const reply = await cdp('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true }, sessionId);
      if (reply.exceptionDetails) throw new Error(reply.result.description ?? reply.exceptionDetails.text);
      return reply.result.value;
    };
    return { targetId, evaluate };
  }
  async function waitFor(probe, label) {
    for (let i = 0; i < 100; i++) {
      if (await probe()) return;
      await new Promise(resolve => setTimeout(resolve, 100));
    }
    throw new Error('Browser did not reach ' + label);
  }

  try {
    assert.equal((await cdp('Extensions.loadUnpacked', { path: extension })).id, id);
  } catch (error) {
    if (!isYandex || !/not found|not available/i.test(error.message)) throw error;
  }
  const { targetId: videoTab, evaluate: page } = await openPage(origin + '/');
  await waitFor(() => page('document.querySelector("video")?.readyState >= 2'), 'video playback');
  const { evaluate: popup } = await openPage('chrome-extension://' + id + '/popup.html');
  await cdp('Target.activateTarget', { targetId: videoTab });
  await waitFor(() => popup('Boolean(globalThis.chrome?.runtime?.id)'), 'extension startup');
  const send = url => popup('(async () => { const {id: tabId} = (await chrome.tabs.query({})).find(t => t.url === ' +
    JSON.stringify(origin + '/') + '); return chrome.runtime.sendMessage({ type: "OPEN_IN_NOXPLAYER", tabId, stream: { url: ' +
    JSON.stringify(origin + url) + ' } }); })()');
  await page('video.play()');
  assert.equal((await send('/missing.webm')).ok, false);
  assert.equal(await page('video.paused'), false);
  assert.deepEqual(await send('/video.webm'), { ok: true, status: 'playing' });
  await waitFor(() => page('video.paused'), 'pause after native confirmation');
  console.log('Installed Bridge: HTTP 404 kept the tab playing; confirmed playback paused it.');
}

run().catch(error => { console.error(error); process.exitCode = 1; }).finally(() => {
  browser?.kill();
  if (player?.pid && player.exitCode === null) {
    try {
      execFileSync('pwsh', ['-NoProfile', '-Command',
      '$p = Get-Process -Id ' + player.pid + '; if (!$p.CloseMainWindow() -or !$p.WaitForExit(5000)) { exit 1 }'
      ], { timeout: 10000, windowsHide: true });
    } catch {
      player.kill();
    }
  }
  server.closeAllConnections();
  server.close();
});
