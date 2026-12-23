const listEl = document.getElementById("list");
const statusEl = document.getElementById("status");
const clearBtn = document.getElementById("clearBtn");

let currentTab = null;
let sending = false;

function setStatus(text, isErr = false) {
  statusEl.textContent = text;
  statusEl.className = isErr ? "status err" : "status";
}

function sendMessage(payload) {
  return new Promise((resolve) => {
    chrome.runtime.sendMessage(payload, (resp) => {
      if (chrome.runtime.lastError) {
        resolve({ ok: false, error: chrome.runtime.lastError.message });
      } else {
        resolve(resp);
      }
    });
  });
}

function renderEmpty() {
  listEl.replaceChildren();
  const hint = document.createElement("div");
  hint.className = "hint";
  hint.textContent =
    "Потоки .m3u8/.mpd пока не пойманы. Нажмите Play в плеере (например, Kodik) на 1 секунду и откройте расширение снова.";
  listEl.appendChild(hint);
}

function renderStreams(streams) {
  if (!streams || streams.length === 0) {
    renderEmpty();
    return;
  }

  listEl.replaceChildren();
  for (const stream of streams) {
    const btn = document.createElement("button");
    btn.className = "item";

    const badge = document.createElement("span");
    badge.className = "badge";
    badge.textContent = stream.quality || "HLS";

    const urlSpan = document.createElement("span");
    urlSpan.className = "url";
    urlSpan.title = stream.url;
    urlSpan.textContent = stream.url.replace(/^https?:\/\//i, "");

    btn.append(badge, urlSpan);

    btn.addEventListener("click", async () => {
      if (sending || !currentTab) return;
      sending = true;
      btn.disabled = true;
      setStatus("Отправка в NoxPlayer…");

      const resp = await sendMessage({
        type: "OPEN_IN_NOXPLAYER",
        tabId: currentTab.id,
        title: currentTab.title || "",
        stream
      });

      sending = false;
      btn.disabled = false;

      if (!resp || !resp.ok) {
        setStatus(
          "Ошибка: " + (resp?.error || "Проверьте регистрацию --register-browser"),
          true
        );
        return;
      }
      setStatus("Запущено в NoxPlayer");
      setTimeout(() => window.close(), 450);
    });

    listEl.appendChild(btn);
  }
}

async function init() {
  const tabs = await chrome.tabs.query({ active: true, currentWindow: true });
  currentTab = tabs[0] || null;
  if (!currentTab) {
    renderEmpty();
    return;
  }

  const resp = await sendMessage({ type: "GET_STREAMS", tabId: currentTab.id });
  renderStreams(resp?.streams || []);
}

clearBtn.addEventListener("click", async () => {
  if (!currentTab) return;
  await sendMessage({ type: "CLEAR_STREAMS", tabId: currentTab.id });
  renderEmpty();
  setStatus("Список очищен");
});

init();
