const NATIVE_HOST_NAME = "com.miniplayer.bridge";
const MAX_STREAMS_PER_TAB = 24;
const STORAGE_PREFIX = "tab_";

// In-memory cache backed by chrome.storage.session so streams survive MV3 service worker restarts.
const tabStreams = new Map();

function storageKey(tabId) {
  return `${STORAGE_PREFIX}${tabId}`;
}

async function getStreams(tabId) {
  if (tabStreams.has(tabId)) return tabStreams.get(tabId);
  try {
    const key = storageKey(tabId);
    const data = await chrome.storage.session.get(key);
    const stored = Array.isArray(data[key]) ? data[key] : [];
    const list = stored.filter((stream) => !isSegmentUrl(stream.url));
    trimStreams(list);
    if (stored.length > list.length) {
      await saveStreams(tabId, list);
    } else {
      tabStreams.set(tabId, list);
    }
    return list;
  } catch (_) {
    return [];
  }
}

async function saveStreams(tabId, list) {
  tabStreams.set(tabId, list);
  try {
    if (list.length > 0) {
      await chrome.storage.session.set({ [storageKey(tabId)]: list });
    } else {
      await chrome.storage.session.remove(storageKey(tabId));
    }
  } catch (_) {}
}

async function clearStreams(tabId) {
  tabStreams.delete(tabId);
  try {
    await chrome.storage.session.remove(storageKey(tabId));
  } catch (_) {}
  updateBadge(tabId, 0);
}

// Short-lived cache of request headers by requestId so onHeadersReceived can attach them
// when a stream is detected by Content-Type rather than URL extension.
const pendingRequestsByTab = new Map();
const tabStates = new Map();
const MAX_PENDING_HEADERS_PER_TAB = 512;

// Request headers the player needs, and their names in a stream entry.
const HEADER_FIELDS = { referer: "referer", origin: "origin", "user-agent": "userAgent", cookie: "cookie" };
const NO_HEADERS = { referer: "", origin: "", userAgent: "", cookie: "" };

function extractHeaders(requestHeaders) {
  const headers = { ...NO_HEADERS };
  for (const { name, value } of requestHeaders || []) {
    const field = HEADER_FIELDS[(name || "").toLowerCase()];
    if (field) headers[field] = value || "";
  }
  return headers;
}

function tabState(tabId) {
  if (!tabStates.has(tabId)) tabStates.set(tabId, { navigating: false, frames: new Set() });
  return tabStates.get(tabId);
}

function beginNavigation(tabId) {
  tabStates.set(tabId, { navigating: true, frames: new Set() });
  pendingRequestsByTab.delete(tabId);
  queued(() => clearStreams(tabId));
}

function rememberRequestHeaders({ tabId, requestId, url, requestHeaders, documentId, frameId }) {
  const state = tabState(tabId);
  if (state.navigating || state.frames.has(frameId) || !documentId || frameId == null || frameId < 0) return;
  let requests = pendingRequestsByTab.get(tabId);
  if (!requests) {
    requests = new Map();
    pendingRequestsByTab.set(tabId, requests);
  }
  if (!requests.has(requestId) && requests.size >= MAX_PENDING_HEADERS_PER_TAB) return;
  const sourceUrl = requests.get(requestId)?.sourceUrl || url;
  requests.set(requestId, { url, sourceUrl, documentId, frameId, state, headers: extractHeaders(requestHeaders) });
}

function takePendingRequest({ tabId, requestId }) {
  const requests = pendingRequestsByTab.get(tabId);
  const request = requests?.get(requestId);
  if (!request) return;
  requests.delete(requestId);
  if (requests.size === 0) pendingRequestsByTab.delete(tabId);
  return request;
}

// Streams of one tab are updated one at a time, so that parallel requests do not
// overwrite each other's read-modify-write of the list.
let storageQueue = Promise.resolve();

function queued(task) {
  storageQueue = storageQueue.then(task).catch(() => {});
  return storageQueue;
}

function urlPath(url) {
  return url.split(/[?#]/, 1)[0];
}

// Media segments are pieces of a stream, never something to open on their own.
function isSegmentUrl(url) {
  const path = urlPath(url);
  return /\.(ts|m4s|m4f|m4a|m4v|cmfv|cmfa|aac|vtt|srt)$/i.test(path) ||
    /\/(?:init(?:ialization)?(?:[-_.]\w+)*|(?:part|chunk|seg(?:ment)?)[-_.]?\d+(?:[-_.]\w+)*)\.mp4$/i.test(path);
}

function isHttpUrl(url) {
  return /^https?:\/\//i.test(url || "");
}

function isStreamUrl(url) {
  if (!isHttpUrl(url)) return false;
  const path = urlPath(url);
  // Segments and page assets, whatever their query mentions.
  if (/\.(ts|m4s|vtt|srt|jpe?g|png|webp|css|js)$/i.test(path)) return false;
  // The second pattern also finds an address passed inside another one.
  return /\.(m3u8|mpd|mp4|webm)$/i.test(path) || /\.(m3u8|mpd|mp4|webm)\?|:hls:manifest/i.test(url);
}

const STREAM_CONTENT_TYPES = {
  "application/vnd.apple.mpegurl": "HLS",
  "application/x-mpegurl": "HLS",
  "application/mpegurl": "HLS",
  "audio/mpegurl": "HLS",
  "audio/x-mpegurl": "HLS",
  "application/dash+xml": "DASH",
  "video/mp4": "MP4",
  "video/webm": "WEBM"
};

function responseContentType(responseHeaders) {
  const header = (responseHeaders || []).find((h) => (h.name || "").toLowerCase() === "content-type");
  return (header?.value || "").toLowerCase().split(";", 1)[0].trim();
}

function detectQualityTag(url, fallbackTag) {
  const path = urlPath(url).replace(/^https?:\/\/[^/]+/i, "");
  const m = path.match(/(?:^|[^\w])(2160|1440|1080|720|480|360|240)p(?!\w)/i) ||
    path.match(/\/(2160|1440|1080|720|480|360|240)(?=[./_:]|$)/i) ||
    url.match(/[?&](?:quality|height|resolution)=(2160|1440|1080|720|480|360|240)p?(?=[&#]|$)/i);
  if (m) return `${m[1]}p`;
  const format = fallbackTag || (/\.(mpd|mp4|webm)(?:[?#]|$)/i.exec(url)?.[1] || "HLS").toUpperCase();
  if (format === "MPD") return "DASH";
  return format === "HLS" && /master|index|playlist/i.test(path) ? "Master HLS" : format;
}

function trimStreams(list) {
  // Keep the newest source and preferentially retain adaptive manifests.
  while (list.length > MAX_STREAMS_PER_TAB) {
    let index = list.findLastIndex((s) => !["HLS", "DASH"].includes(s.type) &&
      !/\.(m3u8|mpd)$/i.test(urlPath(s.url)));
    if (index <= 0) index = list.findLastIndex((s) => s.type !== "DASH" &&
      s.quality !== "Master HLS" && !/\.mpd$/i.test(urlPath(s.url)));
    list.splice(index > 0 ? index : -1, 1);
  }
}

function updateBadge(tabId, count) {
  const text = count > 0 ? String(count) : "";
  chrome.action.setBadgeText({ tabId, text }).catch(() => {});
  if (count > 0) {
    chrome.action.setBadgeBackgroundColor({ tabId, color: "#1e1e2c" }).catch(() => {});
  }
}

async function currentDocument(tabId, frameId, documentId) {
  if (!documentId || frameId == null || frameId < 0) return false;
  try {
    const frame = await chrome.webNavigation.getFrame({ tabId, frameId });
    return frame?.documentId === documentId && (!frame.documentLifecycle || frame.documentLifecycle === "active")
      ? frame : null;
  } catch (_) {
    return false;
  }
}

async function recordStream({ tabId, url, documentId }, { sourceUrl, headers, frameId, state }, type) {
  if (tabStates.get(tabId) !== state || state.navigating || state.frames.has(frameId)) return;
  const frame = await currentDocument(tabId, frameId, documentId);
  if (!frame) return;
  const sourceHost = new URL(frameId && isHttpUrl(frame.url) ? frame.url : url).hostname;
  const list = [...(await getStreams(tabId))];
  if (tabStates.get(tabId) !== state || state.navigating || state.frames.has(frameId)) return;
  const existingIdx = list.findIndex((item) => item.url === url && item.documentId === documentId);
  const entry = { url, sourceUrl, sourceHost, documentId, frameId, ...headers, type, quality: detectQualityTag(url, type), timestamp: Date.now() };

  if (existingIdx >= 0) {
    list.splice(existingIdx, 1);
  }
  list.unshift(entry);
  trimStreams(list);

  await saveStreams(tabId, list);
  updateBadge(tabId, list.length);
}

// Request types that can carry HLS/DASH/MP4/WebM streams (including nested iframes).
const STREAM_REQUESTS = { urls: ["http://*/*", "https://*/*"], types: ["xmlhttprequest", "media", "other"] };

chrome.webRequest.onBeforeSendHeaders.addListener(
  (details) => {
    if (details.tabId >= 0 && !isSegmentUrl(details.url)) rememberRequestHeaders(details);
  },
  STREAM_REQUESTS,
  ["requestHeaders", "extraHeaders"]
);

// Catch extensionless/obfuscated HLS, DASH, MP4, and WebM responses by Content-Type.
chrome.webRequest.onHeadersReceived.addListener(
  (details) => {
    if (details.statusCode >= 300 && details.statusCode < 400) return;
    const request = takePendingRequest(details);
    if (!request || request.url !== details.url || request.documentId !== details.documentId ||
        !(details.statusCode >= 200 && details.statusCode < 300) ||
        details.statusCode === 204 || details.statusCode === 205) return;
    const contentType = responseContentType(details.responseHeaders);
    const tag = Object.hasOwn(STREAM_CONTENT_TYPES, contentType) ? STREAM_CONTENT_TYPES[contentType] : "";
    const isErrorPage = contentType === "text/html" || contentType === "application/xhtml+xml" ||
      contentType === "application/json" || contentType.endsWith("+json");
    if (tag || (!isErrorPage && (isStreamUrl(details.url) || isStreamUrl(request.sourceUrl)))) {
      queued(() => recordStream(details, request, tag));
    }
  },
  STREAM_REQUESTS,
  ["responseHeaders"]
);

chrome.webRequest.onCompleted.addListener(takePendingRequest, STREAM_REQUESTS);
chrome.webRequest.onErrorOccurred.addListener(takePendingRequest, STREAM_REQUESTS);

chrome.tabs.onRemoved.addListener((tabId) => {
  tabStates.delete(tabId);
  pendingRequestsByTab.delete(tabId);
  queued(() => clearStreams(tabId));
});

function clearFrameStreams(tabId, frameId) {
  queued(async () => {
    const streams = await getStreams(tabId);
    const remaining = streams.filter((stream) => stream.frameId !== frameId);
    await saveStreams(tabId, remaining);
    updateBadge(tabId, remaining.length);
  });
}

chrome.webNavigation.onBeforeNavigate.addListener(({ tabId, frameId }) => {
  if (frameId === 0) {
    beginNavigation(tabId);
    return;
  }
  tabState(tabId).frames.add(frameId);
  const requests = pendingRequestsByTab.get(tabId);
  if (requests) {
    for (const [id, request] of requests) {
      if (request.frameId === frameId) requests.delete(id);
    }
  }
  clearFrameStreams(tabId, frameId);
});

chrome.webNavigation.onCommitted.addListener(({ tabId, frameId }) => {
  const state = tabState(tabId);
  if (frameId !== 0) {
    state.frames.delete(frameId);
    // A replaced frame also removes its descendants.
    queued(async () => {
      const streams = await getStreams(tabId);
      const valid = await Promise.all(streams.map((stream) =>
        currentDocument(tabId, stream.frameId, stream.documentId)));
      if (tabStates.get(tabId) !== state) return;
      const remaining = streams.filter((_, index) => valid[index]);
      await saveStreams(tabId, remaining);
      updateBadge(tabId, remaining.length);
    });
    return;
  }
  if (!state.navigating) beginNavigation(tabId);
  tabState(tabId).navigating = false;
});

chrome.webNavigation.onErrorOccurred.addListener(({ tabId, frameId }) => {
  const state = tabState(tabId);
  if (frameId === 0) state.navigating = false;
  else state.frames.delete(frameId);
});

async function pauseVideo(tabId, { documentId, url, sourceUrl, type }) {
  if (!documentId) return;
  try {
    const adaptive = type === "HLS" || type === "DASH" || /\.(m3u8|mpd)$/i.test(urlPath(url));
    await chrome.scripting.executeScript({
      target: { tabId, documentIds: [documentId] },
      args: [url, sourceUrl || url, adaptive],
      func: (streamUrl, originalUrl, adaptiveStream) => {
        const playing = [...document.querySelectorAll("video")].filter((video) => !video.paused);
        const matching = playing.filter((video) => video.currentSrc === streamUrl || video.currentSrc === originalUrl);
        if (matching.length === 1) matching[0].pause();
        else if (adaptiveStream && playing.length === 1 && playing[0].currentSrc.startsWith("blob:")) playing[0].pause();
      }
    });
  } catch (_) {
    // A navigation may have removed the document during the handshake.
  }
}

function sendNativeStream(payload) {
  return new Promise((resolve) => {
    chrome.runtime.sendNativeMessage(NATIVE_HOST_NAME, payload, (resp) => {
      if (chrome.runtime.lastError) {
        resolve({
          ok: false,
          error: chrome.runtime.lastError.message || "Native host error"
        });
      } else {
        if (resp?.ok && resp.status === "playing") {
          resolve(resp);
        } else {
          const messages = {
            invalid_stream: "Плеер отклонил адрес потока",
            playback_failed: "Плеер не смог воспроизвести поток",
            playback_timeout: "Плеер не подтвердил воспроизведение вовремя",
            pipe_connect_failed: "Не удалось подключиться к плееру",
            pipe_transfer_failed: "Не удалось отправить поток в плеер",
            confirmation_unavailable: "Соединение с плеером прервалось"
          };
          resolve({ ok: false, error: messages[resp?.error] ||
            "Плеер не подтвердил воспроизведение. Проверьте версию NoxPlayer." });
        }
      }
    });
  });
}

// Addresses that differ only in the resolution are one video. Returns them as
// "720p<TAB>url" lines, or "" when there is nothing to choose between.
const QUALITY_IN_PATH = /\/(2160|1440|1080|720|480|360|240)p?(?=[./_:]|$)/i;
const QUALITY_PARAM = /^(quality|height|resolution)$/i;

function variantKey(url) {
  const parsed = new URL(url);
  const pathMatch = parsed.pathname.match(QUALITY_IN_PATH);
  let quality = pathMatch?.[1];
  if (pathMatch) parsed.pathname = parsed.pathname.replace(QUALITY_IN_PATH, "/*");
  for (const [key, value] of [...parsed.searchParams]) {
    if (/^t$/i.test(key)) parsed.searchParams.delete(key);
    if (!QUALITY_PARAM.test(key)) continue;
    const match = value.match(/^(2160|1440|1080|720|480|360|240)p?$/i);
    if (!match || (quality && quality !== match[1])) return null;
    quality = match[1];
    if (pathMatch) parsed.searchParams.delete(key);
    else parsed.searchParams.set(key, "*");
  }
  parsed.searchParams.sort();
  parsed.hash = "";
  return quality ? { quality, shape: parsed.href } : null;
}

function qualityVariants(chosen, streams) {
  const selected = variantKey(chosen.url);
  if (!selected) return "";

  const byQuality = new Map();
  for (const stream of [chosen, ...streams]) {
    if (chosen.documentId !== stream.documentId) continue;
    // The player reuses these headers when switching URL.
    if (!Object.keys(NO_HEADERS).every((key) => (chosen[key] || "") === (stream[key] || ""))) continue;
    const variant = variantKey(stream.url);
    if (variant?.shape === selected.shape && !byQuality.has(variant.quality)) {
      byQuality.set(variant.quality, stream.url);
    }
  }
  if (byQuality.size < 2) return "";
  return [...byQuality].map(([quality, url]) => `${quality}p\t${url}`).join("\n");
}

chrome.runtime.onMessage.addListener((msg, _sender, sendResponse) => {
  if (!msg || typeof msg !== "object") return false;

  if (msg.type === "GET_STREAMS") {
    storageQueue.then(() => getStreams(msg.tabId)).then((streams) => sendResponse({ streams }));
    return true;
  }

  if (msg.type === "CLEAR_STREAMS") {
    queued(() => clearStreams(msg.tabId)).then(() => sendResponse({ ok: true }));
    return true;
  }

  if (msg.type === "OPEN_IN_NOXPLAYER" && msg.stream && msg.stream.url) {
    (async () => {
      await storageQueue;
      const state = tabState(msg.tabId);
      const streams = await getStreams(msg.tabId);
      const stream = streams.find((item) => item.url === msg.stream.url &&
        item.documentId === msg.stream.documentId);
      if (!stream || !(await currentDocument(msg.tabId, stream.frameId, stream.documentId)) ||
          tabStates.get(msg.tabId) !== state || state.navigating || state.frames.has(stream.frameId)) {
        sendResponse({ ok: false, error: "Поток изменился. Откройте список заново." });
        return;
      }
      const payload = {
        action: "open_stream",
        confirm: "playback",
        url: stream.url,
        title: msg.title || "Поток из браузера",
        referer: stream.referer || "",
        origin: stream.origin || "",
        user_agent: stream.userAgent || "",
        cookie: stream.cookie || "",
        variants: qualityVariants(stream, streams)
      };
      const response = await sendNativeStream(payload);
      if (response.ok) await pauseVideo(msg.tabId, stream);
      sendResponse(response);
    })();
    return true;
  }

  return false;
});
