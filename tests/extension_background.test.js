// Run: node tests/extension_background.test.js
const assert = require('node:assert');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const source = fs.readFileSync(path.join(__dirname, '../browser_extension/background.js'), 'utf8');
const settle = () => new Promise((resolve) => setTimeout(resolve, 20));

function load(store = {}, nativeResponse = { ok: true, status: "playing" }) {
  const on = {};
  const sent = [];
  const injections = [];
  let documentId = "doc-1";
  const actions = [];
  const event = (name) => ({ addListener: (listener) => { on[name] = listener; } });
  const chrome = {
    webRequest: { onBeforeSendHeaders: event('send'), onHeadersReceived: event('receive'), onCompleted: event('completed'), onErrorOccurred: event('errored') },
    webNavigation: {
      onBeforeNavigate: event('beforeNavigate'), onCommitted: event('committed'), onErrorOccurred: event('navError'),
      getFrame: async ({frameId}) => ({ documentId: frameId === 0 ? documentId : 'child-' + frameId,
        url: frameId ? 'https://kodikplayer.com/season/123?private=1' : 'https://site/' })
    },
    tabs: { onRemoved: event('removed'), onUpdated: event('updated') },
    runtime: {
      onMessage: event('message'),
      sendNativeMessage: (host, payload, done) => { actions.push('native'); sent.push(payload); done(nativeResponse); },
    },
    scripting: { executeScript: async (request) => {
      injections.push(request);
      if (!request.target.documentIds.includes(documentId)) throw new Error('Document navigated');
      actions.push('pause');
    } },
    action: { setBadgeText: async () => {}, setBadgeBackgroundColor: async () => {} },
    storage: { session: {
      get: async (key) => ({ [key]: store[key] }),
      set: async (values) => Object.assign(store, values),
      remove: async (key) => { delete store[key]; },
    } },
  };
  vm.runInNewContext(source, { chrome, URL });
  let id = 0;
  return {
    actions,
    injections,
    navigate: () => { documentId = 'doc-2'; },
    begin: (frameId = 0) => on.beforeNavigate({ tabId: 1, frameId }),
    commit: (frameId = 0) => { if (frameId === 0) documentId = 'doc-2'; on.committed({ tabId: 1, frameId }); },
    open: (stream) => new Promise((resolve) => on.message(
      { type: 'OPEN_IN_NOXPLAYER', tabId: 1, stream }, null, (reply) => resolve({ ...sent.at(-1), reply }))),
    streams: () => new Promise((resolve) =>
      on.message({ type: 'GET_STREAMS', tabId: 1 }, null, (reply) => resolve(reply.streams))),
    clear: () => new Promise((resolve) => on.message({ type: 'CLEAR_STREAMS', tabId: 1 }, null, resolve)),
    request(url, contentType, cookie = 's=1', tabId = 1, frameId = 0) {
      const requestId = String(++id);
      const requestDocument = frameId === 0 ? documentId : 'child-' + frameId;
      on.send({ tabId, requestId, url, frameId, documentId: requestDocument, requestHeaders: [
        { name: 'Referer', value: 'https://site/' }, { name: 'Cookie', value: cookie }] });
      return (statusCode = 200) => on.receive({ tabId, requestId, url, statusCode, frameId, documentId: requestDocument,
        responseHeaders: [{ name: 'Content-Type', value: contentType }] });
    },
  };
}

(async () => {
  // The response must not erase the headers captured with the request.
  let bridge = load();
  const respond = bridge.request('https://cdn/master.m3u8', 'application/vnd.apple.mpegurl');
  await settle();
  assert.strictEqual((await bridge.streams()).length, 0);
  respond(206);
  let list = await bridge.streams();
  assert.strictEqual(list.length, 1);
  assert.strictEqual(list[0].referer, 'https://site/');
  assert.strictEqual(list[0].cookie, 's=1');

  for (const status of [204, 205, 302, 403, 404]) {
    bridge.request('https://cdn/error.m3u8', 'application/vnd.apple.mpegurl')(status);
  }
  bridge.request("https://cdn/login.mp4", "text/html")();
  bridge.request("https://cdn/error.m3u8", "application/problem+json")();
  assert.strictEqual((await bridge.streams()).length, 1);
  bridge.request('https://cdn/master.m3u8', 'application/vnd.apple.mpegurl', '')();
  assert.strictEqual((await bridge.streams())[0].cookie, '');

  const extensionless = bridge.request('https://cdn/manifest', 'application/vnd.apple.mpegurl');
  for (let i = 0; i < 520; i++) bridge.request('https://cdn/unrelated', '', '', 2);
  extensionless();
  assert.strictEqual((await bridge.streams())[0].cookie, 's=1');

  // Segments are not streams.
  await bridge.clear();
  bridge.request('https://cdn/master.m3u8', 'application/vnd.apple.mpegurl')();
  for (const name of ['a.m4s', 'b.ts?x=1', 'c.cmfv']) bridge.request(`https://cdn/${name}`, 'video/mp4')();
  assert.strictEqual((await bridge.streams()).length, 1);

  // Extensionless requests still come through by Content-Type, with headers.
  bridge.request('https://cdn/stream?id=7', 'application/mpegurl')();
  list = await bridge.streams();
  assert.strictEqual(list[0].cookie, 's=1');
  assert.strictEqual(list.length, 2);

  bridge.request('https://cdn/legacy.webm', 'application/x-download')();
  assert.strictEqual((await bridge.streams())[0].url, 'https://cdn/legacy.webm');

  // A stream address inside another address counts; page assets do not.
  bridge.request('https://proxy/get?u=https://cdn/nested.mpd?x=1', 'text/plain')();
  for (const name of ['a.js?u=b.m3u8?x', 'poster.jpg', 'c.vtt', 'page.html']) {
    bridge.request(`https://cdn/${name}`, 'text/plain')();
  }
  list = await bridge.streams();
  assert.strictEqual(list.length, 4);
  assert.strictEqual(list[0].quality, 'DASH');

  await bridge.clear();
  bridge.request('https://cdn/index.mpd', 'application/dash+xml')();
  assert.strictEqual((await bridge.streams())[0].quality, 'DASH');
  bridge.request('https://cdn/master.m3u8', 'application/x-mpegurl')();
  for (const name of ['init.mp4', 'part1.mp4', 'part2.mp4?x=1', 'chunk-003.mp4', 'segment_42.mp4']) {
    bridge.request('https://cdn/' + name, 'video/mp4')();
  }
  assert.strictEqual((await bridge.streams()).length, 2);
  for (let i = 0; i < 40; i++) bridge.request('https://cdn/movie' + i + '.mp4', 'video/mp4')();
  list = await bridge.streams();
  assert.strictEqual(list.length, 24);
  assert.deepStrictEqual(Array.from(list.slice(-2), s => s.url),
    ['https://cdn/master.m3u8', 'https://cdn/index.mpd']);
  bridge.request('https://cdn/movie37.mp4', 'video/mp4')();
  list = await bridge.streams();
  assert.strictEqual(list.length, 24);
  assert.strictEqual(list[0].url, 'https://cdn/movie37.mp4');
  assert.strictEqual(list.filter(s => s.url.endsWith('movie37.mp4')).length, 1);
  for (let i = 0; i < 30; i++) bridge.request('https://cdn/video' + i + '.m3u8', 'application/x-mpegurl')();
  assert.deepStrictEqual(Array.from((await bridge.streams()).slice(-2), s => s.url),
    ['https://cdn/master.m3u8', 'https://cdn/index.mpd']);

  const previous = {tab_1: [{url: 'https://cdn/init.mp4'}, {url: 'https://cdn/video.mp4'}]};
  assert.strictEqual((await load(previous).streams()).length, 1);
  assert.strictEqual(previous.tab_1[0].url, 'https://cdn/video.mp4');

  for (const key of ['quality', 'height', 'resolution']) {
    const query = load();
    for (const value of ['360', '480', '720p', '1080']) {
      query.request('https://cdn/master.m3u8?ep=5&' + key + '=' + value, 'application/x-mpegurl')();
    }
    query.request('https://cdn/master.m3u8?ep=6&' + key + '=240', 'application/x-mpegurl')();
    const choices = await query.streams();
    const variants = (await query.open(choices[2])).variants.split('\n');
    assert.strictEqual(variants.length, 4);
    assert.strictEqual(variants[0], '720p\t' + choices[2].url);
    assert.strictEqual((await query.open(choices[0])).variants, '');
  }

  await bridge.clear();
  assert.strictEqual((await bridge.streams()).length, 0);

  const selected = { url: 'https://cdn/720.mp4', documentId: 'doc-1' };
  const success = load();
  assert.strictEqual((await success.open(selected)).reply.ok, false);
  assert.deepStrictEqual(success.actions, []);
  success.request(selected.url, 'video/mp4')();
  const opened = await success.open({ ...selected, cookie: 'stale' });
  assert.strictEqual(opened.cookie, 's=1');
  assert.strictEqual(opened.confirm, 'playback');
  assert.strictEqual(opened.reply.ok, true);
  assert.deepStrictEqual(success.actions, ['native', 'pause']);
  assert.deepStrictEqual(Array.from(success.injections[0].target.documentIds), ['doc-1']);
  success.navigate();
  assert.strictEqual((await success.open(selected)).reply.ok, false);
  assert.deepStrictEqual(success.actions, ['native', 'pause']);
  for (const response of [{ ok: true }, { ok: false, error: 'playback_failed' },
    { ok: false, error: 'playback_timeout' }, null]) {
    const rejected = load({}, response);
    rejected.request(selected.url, 'video/mp4')();
    assert.strictEqual((await rejected.open(selected)).reply.ok, false);
    assert.deepStrictEqual(rejected.actions, ['native']);
  }

  const queuedNavigation = load();
  queuedNavigation.request('https://cdn/queued.m3u8', 'application/x-mpegurl')();
  queuedNavigation.begin();
  queuedNavigation.commit();
  assert.strictEqual((await queuedNavigation.streams()).length, 0);

  const navigation = load();
  const late = navigation.request('https://cdn/old.m3u8', 'application/x-mpegurl');
  navigation.begin();
  navigation.commit();
  late();
  assert.strictEqual((await navigation.streams()).length, 0);
  navigation.request('https://cdn/new.m3u8', 'application/x-mpegurl')();
  const current = await navigation.streams();
  assert.strictEqual(current.length, 1);
  assert.strictEqual(current[0].documentId, 'doc-2');
  navigation.begin();  // Reload of the same URL also changes the document.
  navigation.commit();
  assert.strictEqual((await navigation.streams()).length, 0);

  const iframe = load();
  iframe.request('https://cdn/top.m3u8', 'application/x-mpegurl')();
  const oldChild = iframe.request('https://cdn/child.m3u8', 'application/x-mpegurl', 's=1', 1, 4);
  iframe.begin(4);
  iframe.commit(4);
  oldChild();
  const remaining = await iframe.streams();
  assert.strictEqual(remaining.length, 1);
  assert.strictEqual(remaining[0].url, 'https://cdn/top.m3u8');

  // The same video in several resolutions travels to the player as one list.
  for (const url of ['https://cdn/a/360.mp4:hls:manifest.m3u8?t=1',
    'https://cdn/a/720.mp4:hls:manifest.m3u8?t=2', 'https://cdn/b/480.mp4:hls:manifest.m3u8']) {
    bridge.request(url, 'application/x-mpegurl')();
  }
  list = await bridge.streams();
  const payload = await bridge.open(list.find((s) => s.url.includes('/a/720')));
  assert.deepStrictEqual(payload.variants.split('\n'), [
    '720p\thttps://cdn/a/720.mp4:hls:manifest.m3u8?t=2',
    '360p\thttps://cdn/a/360.mp4:hls:manifest.m3u8?t=1']);
  assert.strictEqual((await bridge.open(list.find((s) => s.url.includes('/b/')))).variants, '');

  // Resolution changes must never merge different episodes or other media IDs.
  const episodes = load();
  for (const url of [
    'https://cdn/a/720.m3u8?episode=8&season=2',
    'https://cdn/a/360.m3u8?episode=7&season=2',
    'https://cdn/a/480.m3u8?episode=8&season=3'
  ]) episodes.request(url, 'application/x-mpegurl')();
  const episodeStreams = await episodes.streams();
  for (const stream of episodeStreams) {
    assert.strictEqual((await episodes.open(stream)).variants, '');
  }

  const sameEpisode = load();
  for (const url of [
    'https://cdn/a/720.m3u8?episode=8&quality=720',
    'https://cdn/a/360.m3u8?quality=360&episode=8'
  ]) sameEpisode.request(url, 'application/x-mpegurl')();
  const sameStreams = await sameEpisode.streams();
  assert.strictEqual((await sameEpisode.open(sameStreams[0])).variants.split('\n').length, 2);

  const differentHosts = load();
  differentHosts.request('https://cdn1/a/720.m3u8', 'application/x-mpegurl')();
  differentHosts.request('https://cdn2/a/360.m3u8', 'application/x-mpegurl')();
  const hostStreams = await differentHosts.streams();
  assert.strictEqual((await differentHosts.open(hostStreams[0])).variants, '');

  const differentHeaders = load();
  differentHeaders.request('https://cdn/a/720.m3u8', 'application/x-mpegurl', 's=1')();
  differentHeaders.request('https://cdn/a/1080.m3u8', 'application/x-mpegurl', 's=2')();
  const choices = await differentHeaders.streams();
  assert.strictEqual((await differentHeaders.open(choices[0])).variants, '');

  bridge.request('https://cdn/video.mp4?token=key-720-fake', 'video/mp4')();
  assert.strictEqual((await bridge.streams())[0].quality, 'MP4');
  bridge.request('https://cdn/another.mp4?quality=1080p', 'video/mp4')();
  assert.strictEqual((await bridge.streams())[0].quality, '1080p');

  const labels = fs.readFileSync(path.join(__dirname, '../browser_extension/stream-label.js'), 'utf8');
  const streamLabel = vm.runInNewContext(labels + '\nstreamLabel', {URL});
  const embedded = load();
  embedded.request('https://cdn/master.m3u8', 'application/x-mpegurl', '', 1, 4)();
  assert.strictEqual(streamLabel({}, (await embedded.streams())[0], 0).details, 'e1 · HLS · kodikplayer.com');
  const examples = [
    [{title: 'Смотреть Путешествие — 2 сезон 7 серия онлайн'},
      {url: 'https://cdn.test/stream/720p.m3u8?token=hidden', type: 'HLS', quality: '720p'},
      {title: 'Путешествие', details: 'e7 · HLS', usesListPosition: false, quality: '720p'}],
    [{title: 'Путешествие | Видеосайт'},
      {url: 'https://cdn.test/video/S02E08/clip.mp4', type: 'MP4', quality: '1080p'},
      {title: 'Путешествие', details: 'e8 · MP4', usesListPosition: false, quality: '1080p'}],
    [{title: 'Мой фильм — смотреть онлайн', url: 'https://example.test/watch'},
      {url: 'https://cdn.test/video/123456.mp4?token=42', type: 'MP4', quality: 'MP4'},
      {title: 'Мой фильм', details: 'e3 · MP4', usesListPosition: true, quality: 'Качество не указано'}],
    [{url: 'https://example.test/watch?episode=3'},
      {url: 'https://cdn.test/video', quality: 'DASH'},
      {title: 'Видеопоток', details: 'e3 · DASH', usesListPosition: false, quality: 'Качество не указано'}],
  ];
  for (const [tab, stream, expected] of examples) {
    assert.deepStrictEqual({...streamLabel(tab, stream, 2)}, expected);
  }
  assert.deepStrictEqual([0, 1, 2].map((index) => streamLabel({}, {}, index).details),
    ['e1', 'e2', 'e3']);
  console.log('extension background: ok');
})().catch((error) => { console.error(error); process.exit(1); });
