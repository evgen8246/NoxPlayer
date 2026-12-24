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
  const headers = headersObj || { referer: "", origin: "", userAgent: "", cookie: "" };
  const entry = {
    url,
    ...headers,
    quality: detectQualityTag(url, fallbackTag),
    timestamp: Date.now()
  };

  if (existingIdx >= 0) {
    list.splice(existingIdx, 1);
  }
  list.unshift(entry);
  if (list.length > MAX_STREAMS_PER_TAB) {
    list.length = MAX_STREAMS_PER_TAB;
  }

  await saveStreams(tabId, list);
  updateBadge(tabId, list.length);
}

// Listen to request types that can carry HLS/DASH/MP4/WebM streams (including nested iframes).
chrome.webRequest.onBeforeSendHeaders.addListener(
  (details) => {
    if (details.tabId < 0) return;
    if (isMediaManifestUrl(details.url)) {
      recordStream(details.tabId, details.url, extractHeaders(details.requestHeaders));
    } else {
      rememberRequestHeaders(details.requestId, details.requestHeaders);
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
    if (tag && details.url && /^https?:\/\//i.test(details.url)) {
      recordStream(details.tabId, details.url, takeRequestHeaders(details.requestId), tag);
    } else {
      pendingRequestHeaders.delete(details.requestId);
    }
  },
  {
    urls: ["<all_urls>"],
    types: ["xmlhttprequest", "media", "other"]
  },
  ["responseHeaders"]
);

chrome.tabs.onRemoved.addListener((tabId) => {
  clearStreams(tabId);
});

chrome.tabs.onUpdated.addListener((tabId, changeInfo) => {
  if (changeInfo.status === "loading" && changeInfo.url) {
    clearStreams(tabId);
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

chrome.runtime.onMessage.addListener((msg, _sender, sendResponse) => {
  if (!msg || typeof msg !== "object") return false;

  if (msg.type === "GET_STREAMS") {
    getStreams(msg.tabId).then((streams) => sendResponse({ streams }));
    return true;
  }

  if (msg.type === "CLEAR_STREAMS") {
    clearStreams(msg.tabId).then(() => sendResponse({ ok: true }));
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
        cookie: msg.stream.cookie || ""
      };
      sendResponse(await sendNativeStream(payload));
    })();
    return true;
  }

  return false;
});
