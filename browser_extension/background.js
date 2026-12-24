const NATIVE_HOST_NAME = "com.miniplayer.bridge";
const MAX_STREAMS_PER_TAB = 20;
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
    const list = Array.isArray(data[key]) ? data[key] : [];
    tabStreams.set(tabId, list);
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

function rememberRequestHeaders(requestId, requestHeaders) {
  if (!requestId) return;
  if (pendingRequestHeaders.size >= MAX_PENDING_HEADERS) {
    const oldestKey = pendingRequestHeaders.keys().next().value;
    if (oldestKey !== undefined) pendingRequestHeaders.delete(oldestKey);
  }
  pendingRequestHeaders.set(requestId, extractHeaders(requestHeaders));
}

// Streams of one tab are updated one at a time, so that parallel requests do not
// overwrite each other's read-modify-write of the list.
let storageQueue = Promise.resolve();

function queued(task) {
  storageQueue = storageQueue.then(task).catch(() => {});
  return storageQueue;
}

// Media segments are pieces of a stream, never something to open on their own.
function isSegmentUrl(url) {
  const path = url.toLowerCase().split(/[?#]/, 1)[0];
  return /\.(ts|m4s|m4f|m4a|m4v|cmfv|cmfa|aac|vtt|srt)$/.test(path);
}

function isManifest(entry) {
  return !/\.(mp4|webm)$/i.test(entry.url.split(/[?#]/, 1)[0]) &&
    entry.type !== "MP4" && entry.type !== "WEBM";
}

function takeRequestHeaders(requestId) {
  const headers = pendingRequestHeaders.get(requestId);
  if (headers) pendingRequestHeaders.delete(requestId);
  return headers || { referer: "", origin: "", userAgent: "", cookie: "" };
}

function isMediaManifestUrl(url) {
  if (!url || !/^https?:\/\//i.test(url)) return false;
  const lower = url.toLowerCase();
  const path = lower.split(/[?#]/, 1)[0];

  // Ignore individual segments and non-manifest assets.
  if (
    path.endsWith(".ts") ||
    path.endsWith(".m4s") ||
    path.endsWith(".vtt") ||
    path.endsWith(".srt") ||
    path.endsWith(".jpg") ||
    path.endsWith(".jpeg") ||
    path.endsWith(".png") ||
    path.endsWith(".webp") ||
    path.endsWith(".css") ||
    path.endsWith(".js")
  ) {
    return false;
  }

  return (
    path.endsWith(".m3u8") ||
    path.endsWith(".mpd") ||
    path.endsWith(".mp4") ||
    path.endsWith(".webm") ||
    lower.includes(".m3u8?") ||
    lower.includes(".mpd?") ||
    lower.includes(".mp4?") ||
    lower.includes(".webm?") ||
    lower.includes(":hls:manifest")
  );
}

function isMediaContentType(responseHeaders) {
  if (!Array.isArray(responseHeaders)) return "";
  for (const h of responseHeaders) {
    const name = (h.name || "").toLowerCase();
    if (name !== "content-type") continue;
    const val = (h.value || "").toLowerCase().split(";", 1)[0].trim();
    if (
      val === "application/vnd.apple.mpegurl" ||
      val === "application/x-mpegurl" ||
      val === "audio/mpegurl" ||
      val === "audio/x-mpegurl"
    ) {
      return "HLS";
    }
    if (val === "application/dash+xml") return "DASH";
    if (val === "video/mp4") return "MP4";
    if (val === "video/webm") return "WEBM";
  }
  return "";
}

function detectQualityTag(url, fallbackTag) {
  const m = url.match(/(?:^|[^0-9])(2160|1440|1080|720|480|360)(?:p|\.mp4|\.webm|[^0-9]|$)/i);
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

function extractHeaders(requestHeaders) {
  let referer = "";
  let origin = "";
  let userAgent = "";
  let cookie = "";

  if (Array.isArray(requestHeaders)) {
    for (const h of requestHeaders) {
      const name = (h.name || "").toLowerCase();
      if (name === "referer") referer = h.value || "";
      else if (name === "origin") origin = h.value || "";
      else if (name === "user-agent") userAgent = h.value || "";
      else if (name === "cookie") cookie = h.value || "";
    }
  }
  return { referer, origin, userAgent, cookie };
}

async function recordStream(tabId, url, headersObj, fallbackTag) {
  if (tabId < 0) return;

  const list = [...(await getStreams(tabId))];
  const existingIdx = list.findIndex((item) => item.url === url);
  const headers = { referer: "", origin: "", userAgent: "", cookie: "", ...headersObj };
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
  if (list.length > MAX_STREAMS_PER_TAB) {
    // Drop the oldest plain file first: a playlist must not be pushed out.
    let victim = list.length - 1;
    while (victim > 0 && isManifest(list[victim])) victim--;
    list.splice(victim > 0 ? victim : list.length - 1, 1);
  }

  await saveStreams(tabId, list);
  updateBadge(tabId, list.length);
}

// Listen to request types that can carry HLS/DASH/MP4/WebM streams (including nested iframes).
chrome.webRequest.onBeforeSendHeaders.addListener(
  (details) => {
    if (details.tabId < 0) return;
    // Kept until the response arrives, also for URLs recorded right away.
    rememberRequestHeaders(details.requestId, details.requestHeaders);
    if (isMediaManifestUrl(details.url)) {
      const headers = extractHeaders(details.requestHeaders);
      queued(() => recordStream(details.tabId, details.url, headers));
    }
  },
  {
    urls: ["<all_urls>"],
    types: ["xmlhttprequest", "media", "other"]
  },
  ["requestHeaders", "extraHeaders"]
);

// Catch extensionless/obfuscated HLS, DASH, MP4, and WebM responses by Content-Type.
chrome.webRequest.onHeadersReceived.addListener(
  (details) => {
    if (details.tabId < 0) return;
    const tag = isMediaContentType(details.responseHeaders);
    const headers = takeRequestHeaders(details.requestId);
    if (tag && /^https?:\/\//i.test(details.url) && !isSegmentUrl(details.url)) {
      queued(() => recordStream(details.tabId, details.url, headers, tag));
    }
  },
  {
    urls: ["<all_urls>"],
    types: ["xmlhttprequest", "media", "other"]
  },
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
        resolve(resp || { ok: true });
      }
    });
  });
}

// Addresses that differ only in the resolution are one video. Returns them as
// "720p<TAB>url" lines, or "" when there is nothing to choose between.
const QUALITY_IN_PATH = /\/(2160|1440|1080|720|480|360|240)p?(?=[./_:]|$)/i;

function qualityVariants(chosen, streams) {
  const shape = (url) => url.split(/[?#]/, 1)[0].replace(QUALITY_IN_PATH, "/*");
  if (!QUALITY_IN_PATH.test(chosen.url.split(/[?#]/, 1)[0])) return "";

  const byQuality = new Map();
  for (const stream of [chosen, ...streams]) {
    const match = stream.url.split(/[?#]/, 1)[0].match(QUALITY_IN_PATH);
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
      await pauseVideosInTab(msg.tabId);
      const payload = {
        action: "open_stream",
        url: msg.stream.url,
        title: msg.title || "Поток из браузера",
        referer: msg.stream.referer || "",
        origin: msg.stream.origin || "",
        user_agent: msg.stream.userAgent || "",
        cookie: msg.stream.cookie || "",
        variants: qualityVariants(msg.stream, await getStreams(msg.tabId))
      };
      sendResponse(await sendNativeStream(payload));
    })();
    return true;
  }

  return false;
});
