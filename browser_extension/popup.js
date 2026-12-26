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
    "Видеопотоки пока не найдены. Запустите видео на странице и снова откройте расширение.";
  listEl.appendChild(hint);
}

function renderStreams(streams) {
  if (!streams || streams.length === 0) {
    renderEmpty();
    return;
  }

  listEl.replaceChildren();
  for (const [index, stream] of streams.entries()) {
    const btn = document.createElement("button");
    btn.className = "item";

    const label = streamLabel(currentTab, stream, index);
    const info = document.createElement("span");
    info.className = "stream-info";
    const title = document.createElement("span");
    title.className = "stream-title";
    title.title = label.title;
    title.textContent = label.title;
    info.append(title);
    const details = document.createElement("span");
    details.className = "stream-details";
    details.textContent = label.details;
    if (label.usesListPosition) details.title = "Номер потока в списке";
    info.append(details);

    const badge = document.createElement("span");
    badge.className = "badge";
    badge.textContent = label.quality;
    btn.append(info, badge);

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
