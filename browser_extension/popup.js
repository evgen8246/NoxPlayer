const listEl = document.getElementById("list");
const statusEl = document.getElementById("status");
const clearBtn = document.getElementById("clearBtn");

let currentTab = null;

function setStatus(text, isErr = false) {
  statusEl.textContent = text;
  statusEl.className = isErr ? "status err" : "status";
}

function renderStreams(streams) {
  listEl.innerHTML = "";
  if (!streams || streams.length === 0) {
    listEl.innerHTML =
      '<div class="hint">Потоки .m3u8/.mpd пока не пойманы. Нажмите Play в плеере Kodik на 1 секунду и откройте расширение снова.</div>';
    return;
  }

  for (const stream of streams) {
    const btn = document.createElement("button");
    btn.className = "item";

    const badge = document.createElement("span");
    badge.className = "badge";
    badge.textContent = stream.quality || "HLS";

    const urlSpan = document.createElement("span");
    urlSpan.className = "url";
    urlSpan.title = stream.url;
    urlSpan.textContent = stream.url.replace(/^https?:\/\//, "");

    btn.appendChild(badge);
    btn.appendChild(urlSpan);

    btn.onclick = () => {
      setStatus("Отправка в MiniPlayer…");
      chrome.runtime.sendMessage(
        {
          type: "OPEN_IN_MINIPLAYER",
          tabId: currentTab.id,
          title: currentTab.title || "",
          stream
        },
        (resp) => {
          if (!resp || !resp.ok) {
            setStatus(
              "Ошибка: " + (resp?.error || "Проверьте регистрацию --register-browser"),
              true
            );
          } else {
            setStatus("Запущено в MiniPlayer");
            setTimeout(() => window.close(), 500);
          }
        }
      );
    };

    listEl.appendChild(btn);
  }
}

async function init() {
  const tabs = await chrome.tabs.query({ active: true, currentWindow: true });
  currentTab = tabs[0];
  if (!currentTab) return;

  chrome.runtime.sendMessage({ type: "GET_STREAMS", tabId: currentTab.id }, (resp) => {
    renderStreams(resp?.streams || []);
  });
}

clearBtn.onclick = () => {
  if (!currentTab) return;
  chrome.runtime.sendMessage({ type: "CLEAR_STREAMS", tabId: currentTab.id }, () => {
    renderStreams([]);
    setStatus("Список очищен");
  });
};

init();
