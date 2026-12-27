const NATIVE_HOST_NAME = "com.miniplayer.bridge";
const MAX_STREAMS_PER_TAB = 3;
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
    const list = stored.slice(0, MAX_STREAMS_PER_TAB);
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
const pendingRequestHeaders = new Map();
const MAX_PENDING_HEADERS = 200;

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

function rememberRequestHeaders(requestId, requestHeaders) {
  if (!requestId) return;
  if (pendingRequestHeaders.size >= MAX_PENDING_HEADERS) {
    pendingRequestHeaders.delete(pendingRequestHeaders.keys().next().value);
  }
  pendingRequestHeaders.set(requestId, extractHeaders(requestHeaders));
}

function takeRequestHeaders(requestId) {
  const headers = pendingRequestHeaders.get(requestId);
  pendingRequestHeaders.delete(requestId);
  return headers || NO_HEADERS;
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
  return /\.(ts|m4s|m4f|m4a|m4v|cmfv|cmfa|aac|vtt|srt)$/i.test(urlPath(url));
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
  "audio/mpegurl": "HLS",
  "audio/x-mpegurl": "HLS",
  "application/dash+xml": "DASH",
  "video/mp4": "MP4",
  "video/webm": "WEBM"
};

function streamTypeOf(responseHeaders) {
  const header = (responseHeaders || []).find((h) => (h.name || "").toLowerCase() === "content-type");
  const type = (header?.value || "").toLowerCase().split(";", 1)[0].trim();
  return STREAM_CONTENT_TYPES[type] || "";
}

function detectQualityTag(url, fallbackTag) {
  const path = urlPath(url).replace(/^https?:\/\/[^/]+/i, "");
  const m = path.match(/(?:^|[^\w])(2160|1440|1080|720|480|360|240)p(?!\w)/i) ||
    path.match(/\/(2160|1440|1080|720|480|360|240)(?=[./_:]|$)/i) ||
    url.match(/[?&](?:quality|height|resolution)=(2160|1440|1080|720|480|360|240)p?(?=[&#]|$)/i);
  if (m) return `${m[1]}p`;
  if (/master|index|playlist/i.test(url)) return "Master HLS";
  const lower = url.toLowerCase();
  if (lower.includes(".mpd") || fallbackTag === "DASH") return "DASH";
  if (lower.includes(".mp4") || fallbackTag === "MP4") return "MP4";
  if (lower.includes(".webm") || fallbackTag === "WEBM") return "WEBM";
  return fallbackTag || "HLS";
}

function updateBadge(tabId, count) {
  const text = count > 0 ? String(count) : "";
  chrome.action.setBadgeText({ tabId, text }).catch(() => {});
  if (count > 0) {
    chrome.action.setBadgeBackgroundColor({ tabId, color: "#1e1e2c" }).catch(() => {});
  }
}

async function recordStream(tabId, url, requestHeaders, fallbackTag) {
  const list = [...(await getStreams(tabId))];
  const existingIdx = list.findIndex((item) => item.url === url);
  const headers = { ...requestHeaders };
  const previous = list[existingIdx];
  if (previous) {
    // A later sighting without some header must not erase the one we have.
    for (const key of Object.keys(headers)) headers[key] ||= previous[key] || "";
  }
  const type = fallbackTag || previous?.type || "";
  const entry = {
    url,
    ...headers,
    type,
    quality: detectQualityTag(url, type),
    timestamp: Date.now()
  };

  if (existingIdx >= 0) {
    list.splice(existingIdx, 1);
  }
  list.unshift(entry);
  list.splice(MAX_STREAMS_PER_TAB);

  await saveStreams(tabId, list);
  updateBadge(tabId, list.length);
}

// Request types that can carry HLS/DASH/MP4/WebM streams (including nested iframes).
const STREAM_REQUESTS = { urls: ["http://*/*", "https://*/*"], types: ["xmlhttprequest", "media", "other"] };

chrome.webRequest.onBeforeSendHeaders.addListener(
  (details) => {
    if (details.tabId < 0) return;
    // Kept until the response arrives, also for URLs recorded right away.
    rememberRequestHeaders(details.requestId, details.requestHeaders);
    if (isStreamUrl(details.url)) {
      const headers = extractHeaders(details.requestHeaders);
      queued(() => recordStream(details.tabId, details.url, headers));
    }
  },
  STREAM_REQUESTS,
  ["requestHeaders", "extraHeaders"]
);

// Catch extensionless/obfuscated HLS, DASH, MP4, and WebM responses by Content-Type.
chrome.webRequest.onHeadersReceived.addListener(
  (details) => {
    if (details.tabId < 0) return;
    const tag = streamTypeOf(details.responseHeaders);
    const headers = takeRequestHeaders(details.requestId);
    if (tag && isHttpUrl(details.url) && !isSegmentUrl(details.url)) {
      queued(() => recordStream(details.tabId, details.url, headers, tag));
    }
  },
  STREAM_REQUESTS,
  ["responseHeaders"]
);

chrome.tabs.onRemoved.addListener((tabId) => {
  queued(() => clearStreams(tabId));
});

chrome.tabs.onUpdated.addListener((tabId, changeInfo) => {
  if (changeInfo.status === "loading" && changeInfo.url) {
    queued(() => clearStreams(tabId));
  }
});

async function pauseVideosInTab(tabId) {
  try {
    await chrome.scripting.executeScript({
      target: { tabId, allFrames: true },
      func: () => {
        document.querySelectorAll("video, audio").forEach((el) => {
          try { el.pause(); } catch (_) {}
        });
      }
    });
  } catch (_) {
    // Protected pages may reject scripting; safe to ignore.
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

function qualityVariants(chosen, streams) {
  const shape = (url) => urlPath(url).replace(QUALITY_IN_PATH, "/*");
  if (!QUALITY_IN_PATH.test(urlPath(chosen.url))) return "";

  const byQuality = new Map();
  for (const stream of [chosen, ...streams]) {
    // The player reuses these headers when switching URL.
    if (!Object.keys(NO_HEADERS).every((key) => (chosen[key] || "") === (stream[key] || ""))) continue;
    const match = urlPath(stream.url).match(QUALITY_IN_PATH);
    if (match && shape(stream.url) === shape(chosen.url) && !byQuality.has(match[1])) {
      byQuality.set(match[1], stream.url);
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
      const payload = {
        action: "open_stream",
        confirm: "playback",
        url: msg.stream.url,
        title: msg.title || "Поток из браузера",
        referer: msg.stream.referer || "",
        origin: msg.stream.origin || "",
        user_agent: msg.stream.userAgent || "",
        cookie: msg.stream.cookie || "",
        variants: qualityVariants(msg.stream, await getStreams(msg.tabId))
      };
      const response = await sendNativeStream(payload);
      if (response.ok) await pauseVideosInTab(msg.tabId);
      sendResponse(response);
    })();
    return true;
  }

  return false;
});
