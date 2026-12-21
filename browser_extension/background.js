const NATIVE_HOST_NAME = "com.miniplayer.bridge";
const MAX_STREAMS_PER_TAB = 20;

// tabId -> Array<{ url, referer, origin, userAgent, cookie, quality, isMaster, timestamp }>
const tabStreams = new Map();

function isMediaManifestUrl(url) {
  if (!url || !url.startsWith("http")) return false;
  const lower = url.toLowerCase();

  // Игнорируем отдельные сегменты и служебные треки
  if (lower.includes(".ts?") || lower.endsWith(".ts") || lower.endsWith(".m4s")) {
    return false;
  }

  return (
    lower.includes(".m3u8") ||
    lower.includes(":hls:manifest") ||
    lower.includes(".mpd")
  );
}

function detectQualityTag(url) {
  const m = url.match(/(?:^|[^0-9])(2160|1440|1080|720|480|360)(?:p|\.mp4|[^0-9]|$)/i);
  if (m) return `${m[1]}p`;
  if (/master|index|playlist/i.test(url)) return "Master HLS";
  if (url.toLowerCase().includes(".mpd")) return "DASH";
  return "HLS";
}

function updateBadge(tabId) {
  const list = tabStreams.get(tabId) || [];
  const text = list.length > 0 ? String(list.length) : "";
  chrome.action.setBadgeText({ tabId, text }).catch(() => {});
  if (list.length > 0) {
    chrome.action.setBadgeBackgroundColor({ tabId, color: "#1e1e2c" }).catch(() => {});
  }
}

function recordStream(tabId, url, requestHeaders) {
  if (tabId < 0) return;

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

  const list = tabStreams.get(tabId) || [];
  const existingIdx = list.findIndex((item) => item.url === url);
  const entry = {
    url,
    referer,
    origin,
    userAgent,
    cookie,
    quality: detectQualityTag(url),
    timestamp: Date.now()
  };

  if (existingIdx >= 0) {
    // Обновляем заголовки и поднимаем поток вверх списка
    list.splice(existingIdx, 1);
  }
  list.unshift(entry);

  if (list.length > MAX_STREAMS_PER_TAB) {
    list.length = MAX_STREAMS_PER_TAB;
  }

  tabStreams.set(tabId, list);
  updateBadge(tabId);
}

// Слушаем все фреймы (включая вложенные iframe Kodik)
const extraInfoSpec = ["requestHeaders", "extraHeaders"];
chrome.webRequest.onBeforeSendHeaders.addListener(
  (details) => {
    if (details.tabId >= 0 && isMediaManifestUrl(details.url)) {
      recordStream(details.tabId, details.url, details.requestHeaders);
    }
  },
  { urls: ["<all_urls>"] },
  extraInfoSpec
);

chrome.tabs.onRemoved.addListener((tabId) => {
  tabStreams.delete(tabId);
});

chrome.tabs.onUpdated.addListener((tabId, changeInfo) => {
  if (changeInfo.status === "loading" && changeInfo.url) {
    tabStreams.delete(tabId);
    updateBadge(tabId);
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
    // На некоторых защищённых страницах executeScript может быть недоступен — не критично
  }
}

chrome.runtime.onMessage.addListener((msg, _sender, sendResponse) => {
  if (!msg || typeof msg !== "object") return false;

  if (msg.type === "GET_STREAMS") {
    const list = tabStreams.get(msg.tabId) || [];
    sendResponse({ streams: list });
    return false;
  }

  if (msg.type === "CLEAR_STREAMS") {
    tabStreams.delete(msg.tabId);
    updateBadge(msg.tabId);
    sendResponse({ ok: true });
    return false;
  }

  if (msg.type === "OPEN_IN_MINIPLAYER") {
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

      chrome.runtime.sendNativeMessage(NATIVE_HOST_NAME, payload, (resp) => {
        if (chrome.runtime.lastError) {
          sendResponse({
            ok: false,
            error: chrome.runtime.lastError.message || "Native host error"
          });
        } else {
          sendResponse(resp || { ok: true });
        }
      });
    })();
    return true; // асинхронный ответ
  }

  return false;
});
