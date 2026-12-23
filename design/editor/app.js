const pick = (selector, root = document) => root.querySelector(selector);
const all = (selector, root = document) => [...root.querySelectorAll(selector)];
const player = pick('#player');
const viewport = pick('#viewport');
const canvas = pick('.canvas');
const controls = pick('#controls');
const target = pick('#target');
const status = pick('#status');
const storageKey = 'nox-player-designer-release-1.4.1-theme-3';

const geometry = {
  width: ['Ширина', 64, 3840, 'px'],
  height: ['Высота', 12, 2160, 'px'],
  radius: ['Скругление', 0, 150, 'px'],
  border: ['Толщина контура', 0, 12, 'px'],
  pad: ['Внутренний отступ', 0, 100, 'px'],
  gap: ['Интервал', 0, 100, 'px'],
  font: ['Размер текста', 8, 72, 'px'],
  'control-width': ['Ширина правой капсулы', 96, 640, 'px'],
  'glow-x': ['Ширина свечения', 0, 1800, 'px'],
  'glow-y': ['Высота свечения', 0, 1500, 'px']
};
const palette = {
  surface: 'Заливка', text: 'Текст', accent: 'Акцент', rim: 'Контур',
  'glow-top': 'Свечение сверху', 'glow-bottom': 'Свечение снизу',
  'gradient-end': 'Конец градиента', field: 'Поля ввода', 'field-border': 'Контур полей',
  primary: 'Главная кнопка', 'primary-text': 'Текст главной кнопки'
};
const positionFields = {
  'offset-x': ['Смещение X', -1200, 1200, 'px'],
  'offset-y': ['Смещение Y', -900, 900, 'px']
};
const glassStyleOptions = {
  standard: 'Стандартное (blur)',
  frosted: 'Матовое (с зерном)',
  acrylic: 'Акрил (тёмный)',
  crystal: 'Кристальное (чёткий блик)',
  flat: 'Плоское (Direct2D, без blur)',
  outline: 'Контурное (прозрачное)'
};
const blendModeOptions = {
  normal: 'Обычный (normal)',
  luminosity: 'Светимость (luminosity)',
  overlay: 'Перекрытие (overlay)',
  'soft-light': 'Мягкий свет (soft-light)',
  screen: 'Освещение (screen)',
  multiply: 'Умножение (multiply)'
};
const optics = {
  opacity: ['Непрозрачность заливки', 0, 100, ''],
  'rim-opacity': ['Непрозрачность контура', 0, 100, ''],
  'primary-opacity': ['Непрозрачность главной кнопки', 0, 100, ''],
  blur: ['Размытие', 0, 80, 'px'],
  saturation: ['Насыщенность фона', 0, 300, ''],
  brightness: ['Яркость фона', 25, 220, ''],
  contrast: ['Контраст фона', 50, 200, ''],
  grain: ['Зернистость / шум стекла', 0, 100, ''],
  shine: ['Блик', 0, 100, ''],
  shadow: ['Размах тени', 0, 90, 'px']
};
const glass = {opacity:54, blur:18, saturation:156, brightness:105, contrast:100, grain:0, shine:44, shadow:24};
const common = {
  opacity:30, 'rim-opacity':28, blur:0, saturation:100, brightness:100, contrast:100, grain:0, shine:0, shadow:0,
  radius:11, border:1, font:14, surface:'#14141c', text:'#ffffff', rim:'#ffffff',
  'offset-x':0, 'offset-y':0, 'glass-style':'standard', 'blend-mode':'normal'
};
const dialog = {
  ...common, radius:14, font:12, surface:'#111119', text:'#f7f7fc', rim:'#42445b',
  field:'#232435', 'field-border':'#66698d', accent:'#b1c0ff', opacity:100, 'rim-opacity':100
};
const card = {
  ...common, width:270, height:168, radius:18, 'rim-opacity':16, opacity:100, accent:'#ffffff'
};
const defaults = {
  player: {...common, width:1280, height:720, gap:24, radius:16, font:16, surface:'#111119', opacity:100, border:0, shadow:65, 'glow-top':'#4664d2', 'glow-bottom':'#b9507a', 'glow-x':700, 'glow-y':500},
  bar: {...common, width:1240, height:64, pad:18, font:18, radius:14, surface:'#192033', text:'#f1f3ff', rim:'#a8b8e4', opacity:58, 'rim-opacity':50, blur:22, saturation:115, shine:32, shadow:24},
  card: {...card, surface:'#f3a46a', 'gradient-end':'#3b2a5e'},
  card2: {...card, surface:'#4fb3bf', 'gradient-end':'#0f2a4a'},
  card3: {...card, surface:'#8fbf6a', 'gradient-end':'#173826'},
  card4: {...card, surface:'#e07a9b', 'gradient-end':'#2b1746'},
  homeButton: {...common, width:168, height:44, radius:22, surface:'#ffffff', opacity:8, 'rim-opacity':30, primary:'#ffffff', 'primary-text':'#111111', 'primary-opacity':100},
  drop: {...common, width:1152, height:200, font:18, radius:32, surface:'#ffffff', opacity:8, 'rim-opacity':30},
  hud: {...common, width:960, height:64, 'control-width':258, gap:12, radius:32, pad:100, accent:'#ffffff'},
  hudPlay: {...common, width:64, height:64, radius:32, opacity:17, blur:5, saturation:178, brightness:112, shine:45, shadow:24},
  hudTrack: {...common, width:560, height:64, radius:32, opacity:17, blur:5, saturation:178, brightness:112, shine:45, shadow:24, accent:'#ffffff'},
  hudControls: {...common, width:258, height:64, radius:32, opacity:17, blur:5, saturation:178, brightness:112, shine:45, shadow:24},
  playlist: {...common, width:320, height:670, pad:16, radius:24, opacity:56},
  settings: {...dialog, width:560, height:529},
  url: {...dialog, width:490, height:203}
};
const nodes = {
  player:[player], bar:[pick('.titlebar')], card:[pick('[data-film="0"]')],
  card2:[pick('[data-film="1"]')], card3:[pick('[data-film="2"]')], card4:[pick('[data-film="3"]')],
  homeButton:all('.home-button'), drop:[pick('#drop-file')], hud:[pick('.hud'),pick('#hud-popup')],
  hudPlay:[pick('.hud-play')], hudTrack:[pick('.hud-track')], hudControls:[pick('.hud-controls')],
  playlist:[pick('#playlist')], settings:[pick('#settings')], url:[pick('#url')]
};
const cards = all('.card');
const presets = {
  'Как в релизе':null,
  'Liquid Glass':{...glass, 'glass-style':'standard', 'blend-mode':'normal'},
  'Матовое':{opacity:72, blur:32, saturation:90, brightness:92, contrast:104, grain:35, shine:17, shadow:14, 'glass-style':'frosted'},
  'Прозрачное':{opacity:17, blur:5, saturation:178, brightness:112, contrast:100, grain:0, shine:58, shadow:30, 'glass-style':'crystal'},
  'Акрил':{opacity:56, blur:26, saturation:135, brightness:88, contrast:110, grain:42, shine:28, shadow:26, 'glass-style':'acrylic'},
  'Плоское':{opacity:65, blur:0, saturation:100, brightness:100, contrast:100, grain:0, shine:0, shadow:0, 'glass-style':'flat'},
  'Контур':{opacity:0, blur:0, saturation:100, brightness:100, contrast:100, grain:0, shine:0, shadow:0, 'rim-opacity':60, 'glass-style':'outline'}
};
const scenes = ['mountains.jpg', 'city.jpg', 'fields.jpg', 'city.jpg'];
const media = pick('#media');
const still = pick('#still');
const timeline = pick('#timeline');
const play = pick('#play');
const position = pick('#position');
let objectUrl;
let simulatedPlayback;
let tab = 'glass';
let baseView = 'home';
let urlAnchor = pick('.top-url');

function normalize(key, value, fallback) {
  if (key === 'glass-style') return value in glassStyleOptions ? value : fallback;
  if (key === 'blend-mode') return value in blendModeOptions ? value : fallback;
  const fields = geometry[key] || positionFields[key] || optics[key];
  if (!fields) return /^#[0-9a-f]{6}$/i.test(value) ? value : fallback;
  if (value === '' || !Number.isFinite(Number(value))) return fallback;
  return Math.min(fields[2], Math.max(fields[1], Number(value)));
}
function buildReleaseState() {
  const result = structuredClone(defaults);
  if (typeof initialTheme === 'object' && initialTheme) {
    for (const [name, values] of Object.entries(defaults)) {
      for (const [key, value] of Object.entries(values)) {
        result[name][key] = normalize(key, initialTheme?.[name]?.[key] ?? value, value);
      }
    }
  }
  return result;
}
const releaseState = buildReleaseState();
let state = structuredClone(releaseState);
try {
  const saved = JSON.parse(localStorage.getItem(storageKey)) ?? releaseState;
  if (saved.settings?.height === 495) saved.settings.height = defaults.settings.height;
  if (saved.url?.width === 543 && saved.url?.height === 257) {
    saved.url.width = defaults.url.width;
    saved.url.height = defaults.url.height;
  }
  for (const [name, values] of Object.entries(releaseState)) {
    for (const [key, value] of Object.entries(values)) {
      state[name][key] = normalize(key, saved?.[name]?.[key] ?? value, value);
    }
  }
} catch {}

function save() {
  try { localStorage.setItem(storageKey, JSON.stringify(state)); } catch {}
}
function fit() {
  const {width, height} = state.player;
  const canvasStyle = getComputedStyle(canvas);
  const availableWidth = canvas.clientWidth - parseFloat(canvasStyle.paddingLeft) - parseFloat(canvasStyle.paddingRight);
  const availableHeight = canvas.clientHeight - parseFloat(canvasStyle.paddingTop) - parseFloat(canvasStyle.paddingBottom);
  const scale = Math.min(1, availableWidth / width, availableHeight / height);
  viewport.style.width = `${width * scale}px`;
  viewport.style.height = `${height * scale}px`;
  player.style.setProperty('--home-scale', Math.min(width / 1280, height / 720));
  player.style.transform = `scale(${scale})`;
  positionUrl();
  pick('#dimensions').value = `${width} × ${height} px · ${Math.round(scale * 100)}%`;
}
const hudParts = ['hudPlay', 'hudTrack', 'hudControls'];
const hudSharedKeys = new Set([
  'opacity', 'rim-opacity', 'blur', 'saturation', 'brightness', 'contrast', 'grain', 'shine', 'shadow',
  'radius', 'border', 'font', 'surface', 'text', 'rim', 'accent', 'glass-style', 'blend-mode', 'height'
]);
function syncHudPartFromMaster(key) {
  if (key === 'control-width') {
    state.hudControls.width = state.hud['control-width'];
    apply('hudControls');
    return;
  }
  if (!hudSharedKeys.has(key)) return;
  for (const part of hudParts) {
    if (key in state[part]) {
      state[part][key] = state.hud[key];
      if (part === 'hudPlay' && key === 'height') {
        state.hudPlay.width = state.hud.height;
      }
      apply(part);
    }
  }
}
function apply(name) {
  for (const item of nodes[name]) {
    for (const [key, value] of Object.entries(state[name])) {
      if (key === 'glass-style') {
        item.dataset.glassStyle = value;
        continue;
      }
      const unit = (geometry[key] || positionFields[key] || optics[key])?.[3] || '';
      item.style.setProperty('--' + key, value + unit);
    }
    if (name === 'hudPlay') {
      item.style.width = `${state.hudPlay.width}px`;
      item.style.height = `${state.hudPlay.height}px`;
    } else if (name === 'hudTrack') {
      item.style.height = `${state.hudTrack.height}px`;
    } else if (name === 'hudControls') {
      item.style.width = `${state.hudControls.width}px`;
      item.style.height = `${state.hudControls.height}px`;
    }
  }
  player.style.width = `${state.player.width}px`;
  player.style.height = `${state.player.height}px`;
  fit();
}
function addSelectControl(container, labelText, optionsMap, currentValue, onChange) {
  const wrapper = document.createElement('label');
  wrapper.className = 'select-control';
  wrapper.textContent = labelText;
  const select = document.createElement('select');
  for (const [val, text] of Object.entries(optionsMap)) {
    const opt = document.createElement('option');
    opt.value = val;
    opt.textContent = text;
    if (val === currentValue) opt.selected = true;
    select.append(opt);
  }
  select.onchange = () => onChange(select.value);
  wrapper.append(select);
  container.append(wrapper);
}
function drawControls() {
  const name = target.value;
  const values = state[name];
  const fields = {size:geometry, pos:positionFields, color:palette, glass:optics}[tab];
  controls.replaceChildren();
  if (tab === 'glass') {
    const buttons = document.createElement('div');
    buttons.className = 'glass-presets';
    for (const [label, preset] of Object.entries(presets)) {
      const button = document.createElement('button');
      button.textContent = label;
      button.onclick = () => {
        if (preset) Object.assign(values, preset);
        else {
          for (const key of [...Object.keys(optics), 'glass-style', 'blend-mode']) {
            if (key in releaseState[name]) values[key] = releaseState[name][key];
          }
        }
        if (name === 'hud') {
          for (const key of [...Object.keys(optics), 'glass-style', 'blend-mode']) {
            syncHudPartFromMaster(key);
          }
        }
        apply(name); drawControls(); save();
      };
      buttons.append(button);
    }
    controls.append(buttons);
    if ('glass-style' in values) {
      addSelectControl(controls, 'Тип стекла / размытия', glassStyleOptions, values['glass-style'], v => {
        values['glass-style'] = v;
        if (name === 'hud') syncHudPartFromMaster('glass-style');
        apply(name); save();
      });
    }
    if ('blend-mode' in values) {
      addSelectControl(controls, 'Режим прозрачности (наложение)', blendModeOptions, values['blend-mode'], v => {
        values['blend-mode'] = v;
        if (name === 'hud') syncHudPartFromMaster('blend-mode');
        apply(name); save();
      });
    }
  }
  if (tab === 'pos') {
    const resetPos = document.createElement('button');
    resetPos.className = 'inline-action';
    resetPos.textContent = 'Сбросить смещение элемента (X=0, Y=0)';
    resetPos.onclick = () => {
      values['offset-x'] = 0;
      values['offset-y'] = 0;
      apply(name); drawControls(); save();
    };
    controls.append(resetPos);
  }
  for (const [key, field] of Object.entries(fields)) {
    if (!(key in values)) continue;
    const wrapper = document.createElement('div');
    const label = document.createElement('label');
    label.htmlFor = `value-${key}`;
    label.textContent = typeof field === 'string' ? field : field[0];
    const input = document.createElement('input');
    const slider = document.createElement('input');
    input.id = label.htmlFor;
    const isColor = typeof field === 'string';
    wrapper.className = isColor ? 'color-control' : 'number-control';
    input.type = isColor ? 'text' : 'number';
    slider.type = isColor ? 'color' : 'range';
    if (!isColor) {
      for (const element of [input, slider]) {
        element.min = field[1];
        element.max = field[2];
        element.step = 'any';
      }
    }
    input.value = slider.value = values[key];
    slider.setAttribute('aria-label', label.textContent);
    const update = value => {
      values[key] = normalize(key, value, values[key]);
      slider.value = values[key];
      if (name === 'hud') syncHudPartFromMaster(key);
      apply(name);
      save();
    };
    slider.oninput = () => { update(slider.value); input.value = values[key]; };
    input.oninput = () => {
      if ((isColor && /^#[\da-f]{6}$/i.test(input.value)) || (!isColor && input.value !== '')) update(input.value);
    };
    input.onchange = () => { update(input.value); input.value = values[key]; };
    wrapper.append(label, ...(isColor ? [slider, input] : [input, slider]));
    controls.append(wrapper);
  }
}
function positionUrl() {
  const dialog = pick('#url');
  if (dialog.hidden) return;
  const frame = player.getBoundingClientRect();
  const button = urlAnchor.getBoundingClientRect();
  const scale = frame.width / player.offsetWidth;
  if (!scale) return;
  const right = (button.right - frame.left) / scale;
  const bottom = (button.bottom - frame.top) / scale;
  const top = (button.top - frame.top) / scale;
  const x = Math.min(Math.max(0, right - dialog.offsetWidth), player.clientWidth - dialog.offsetWidth);
  const floor = player.clientHeight - dialog.offsetHeight;
  const above = bottom + 4 > floor && top - dialog.offsetHeight - 4 >= 0;
  const y = above ? top - dialog.offsetHeight - 4 : Math.min(bottom + 4, floor);
  const origin = Math.max(0, Math.min(dialog.offsetWidth, right - x - button.width / scale / 2));
  dialog.style.setProperty('--anchor-x', x + 'px');
  dialog.style.setProperty('--anchor-y', y + 'px');
  dialog.style.setProperty('--origin-x', origin + 'px');
  dialog.style.setProperty('--origin-y', above ? '100%' : '0');
  dialog.style.setProperty('--reveal-y', above ? '8px' : '-8px');
}

function show(view) {
  const modal = view === 'url' || view === 'settings';
  const urlWasOpen = !pick('#url').hidden;
  if (!modal) baseView = view;
  player.dataset.view = baseView;
  pick('.home').hidden = baseView !== 'home';
  pick('.video-view').hidden = baseView !== 'video';
  pick('#hud-popup').hidden = true;
  pick('.shade').hidden = !modal;
  pick('#settings').hidden = view !== 'settings';
  pick('#url').hidden = view !== 'url';
  if (view === 'url') {
    if (!urlAnchor.getClientRects().length) urlAnchor = pick('.top-url');
    positionUrl();
    pick('#media-url').focus({preventScroll:true});
  } else if (urlWasOpen && !modal) {
    urlAnchor.focus({preventScroll:true});
  }
  for (const button of all('[data-view]', pick('.toolbar'))) button.setAttribute('aria-pressed', button.dataset.view === view);
}
function selectView(view) {
  target.value = {home:'player',video:'hud',settings:'settings',url:'url'}[view];
  show(view);
  drawControls();
}
function stopSimulatedPlayback() {
  clearInterval(simulatedPlayback);
  simulatedPlayback = undefined;
  play.textContent = '▶';
  play.setAttribute('aria-label', 'Воспроизвести');
}
function showScene(index) {
  stopSimulatedPlayback();
  media.pause();
  media.removeAttribute('src');
  media.load();
  if (objectUrl) { URL.revokeObjectURL(objectUrl); objectUrl = undefined; }
  media.hidden = true;
  still.hidden = false;
  still.src = 'assets/' + scenes[index];
  timeline.value = [60, 38, 76, 47][index];
  showTime();
  selectView('video');
}
function openMedia(url) {
  stopSimulatedPlayback();
  media.src = url;
  media.hidden = false;
  still.hidden = true;
  pick('#media-error').textContent = '';
  selectView('video');
  media.play().catch(() => {});
}
for (const button of all('[data-view]', pick('.toolbar'))) {
  button.onclick = () => {
    if (button.dataset.view === 'video' && !still.getAttribute('src') && !media.getAttribute('src')) showScene(0);
    else selectView(button.dataset.view);
  };
}
for (const button of all('[data-open]')) button.onclick = () => {
  if (button.dataset.open === 'url') urlAnchor = button;
  selectView(button.dataset.open);
};
for (const button of all('[data-close]')) button.onclick = () => selectView(baseView);
for (const button of all('[data-film]')) button.onclick = () => showScene(Number(button.dataset.film));
for (const button of all('[data-tab]')) button.onclick = () => {
  tab = button.dataset.tab;
  for (const item of all('[data-tab]')) item.setAttribute('aria-pressed', item === button);
  drawControls();
};
target.onchange = () => {
  const view = {player:'home', card:'home', card2:'home', card3:'home', card4:'home', homeButton:'home', drop:'home', hud:'video', hudPlay:'video', hudTrack:'video', hudControls:'video', settings:'settings', url:'url'}[target.value];
  if (target.value === 'playlist') {
    pick('#playlist').hidden = false;
  }
  if (view === 'video' && !still.getAttribute('src') && !media.getAttribute('src')) showScene(0);
  else if (view) show(view);
  updateSelectionOutline();
  drawControls();
};
document.addEventListener('keydown', event => {
  if (event.code === 'KeyP' && !event.ctrlKey && !event.altKey && !event.metaKey &&
      !event.target.closest('input,select,textarea,[contenteditable]') && pick('.shade').hidden) {
    playlist.hidden = !playlist.hidden;
  }
  if (event.key === 'Escape' && !pick('.shade').hidden) selectView(baseView);
});
for (const id of ['#open-file','#drop-file']) pick(id).onclick = () => pick('#media-file').click();
const playlist = pick('#playlist');
for (const card of cards) {
  const entry = document.createElement('button');
  entry.textContent = card.querySelector('strong').textContent;
  entry.onclick = () => showScene(Number(card.dataset.film));
  pick("#playlist-entries").append(entry);
}
pick('#playlist-add').onclick = () => pick('#media-file').click();
pick('#playlist-clear').onclick = () => {
  pick('#playlist-entries').replaceChildren();
  pick('#playlist strong').textContent = 'Плейлист (0)';
};
function showTime() {
  const length = Number.isFinite(media.duration) && !media.hidden ? media.duration : 960;
  const seconds = Math.floor(length * Number(timeline.value) / 100);
  position.value = `${String(Math.floor(seconds / 60)).padStart(2, '0')}:${String(seconds % 60).padStart(2, '0')}`;
}
const popup = pick('#hud-popup');
function showMenu(labels, action) {
  popup.replaceChildren();
  for (const label of labels) {
    const option = document.createElement('button');
    option.textContent = label;
    option.onclick = () => { action(label); popup.hidden = true; };
    popup.append(option);
  }
  popup.hidden = false;
}
pick('#speed').onclick = () => showMenu(['0.5×','0.75×','1×','1.25×','1.5×','2×'], label => {
  pick('#speed').textContent = label;
  media.playbackRate = Number(label.slice(0,-1));
});
pick('#tracks').onclick = () => showMenu(['Звуковая дорожка','Субтитры'], () => {});
pick('#volume').onclick = () => {
  media.muted = !media.muted;
  pick('#volume').textContent = media.muted ? '◖×' : '◖))';
};
pick('#fullscreen').onclick = () => {
  if (document.fullscreenElement) document.exitFullscreen().catch(() => {});
  else canvas.requestFullscreen().catch(() => {});
};
pick('#media-file').onchange = event => {
  const file = event.target.files[0];
  if (!file) return;
  if (objectUrl) URL.revokeObjectURL(objectUrl);
  objectUrl = URL.createObjectURL(file);
  openMedia(objectUrl);
};
pick('#url-form').onsubmit = event => {
  event.preventDefault();
  const url = new URL(pick('#media-url').value);
  if (!['http:', 'https:'].includes(url.protocol)) {
    pick('#media-error').textContent = 'Введите ссылку HTTP или HTTPS.';
    return;
  }
  if (objectUrl) { URL.revokeObjectURL(objectUrl); objectUrl = undefined; }
  openMedia(url.href);
};
media.addEventListener('error', () => {
  if (!media.getAttribute('src')) return;
  selectView('url');
  pick('#media-error').textContent = 'Браузер не смог воспроизвести видео. Проверьте ссылку и формат.';
});
function playing(active) {
  play.textContent = active ? '❚❚' : '▶';
  play.setAttribute('aria-label', active ? 'Пауза' : 'Воспроизвести');
}
media.addEventListener('play', () => playing(true));
media.addEventListener('pause', () => playing(false));
media.addEventListener('timeupdate', () => {
  if (!Number.isFinite(media.duration) || !media.duration) return;
  timeline.value = Math.round(100 * media.currentTime / media.duration);
  showTime();
});
timeline.oninput = () => {
  if (!media.hidden && Number.isFinite(media.duration)) media.currentTime = media.duration * Number(timeline.value) / 100;
  showTime();
};
play.onclick = () => {
  if (!media.hidden) { if (media.paused) media.play().catch(() => {}); else media.pause(); return; }
  if (simulatedPlayback) { stopSimulatedPlayback(); return; }
  if (Number(timeline.value) >= 100) timeline.value = 0;
  playing(true);
  simulatedPlayback = setInterval(() => {
    timeline.value = Number(timeline.value) + 1;
    showTime();
    if (Number(timeline.value) >= 100) stopSimulatedPlayback();
  }, 1000);
};
pick('#reset').onclick = () => {
  state = structuredClone(releaseState);
  for (const name of Object.keys(state)) apply(name);
  drawControls();
  save();
  status.textContent = 'Восстановлены настройки актуального релиза (1.5.9).';
};
pick('#export').onclick = () => {
  const url = URL.createObjectURL(new Blob([JSON.stringify(state, null, 2)], {type:'application/json'}));
  const link = document.createElement('a');
  link.href = url;
  link.download = 'noxplayer-theme.json';
  link.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
  status.textContent = 'Тема выгружена в JSON.';
};
pick('#import').onclick = () => pick('#import-file').click();
pick('#import-file').onchange = async event => {
  const file = event.target.files[0];
  if (!file) return;
  try {
    const parsed = JSON.parse(await file.text());
    for (const [name, values] of Object.entries(defaults)) {
      for (const [key, value] of Object.entries(values)) {
        state[name][key] = normalize(key, parsed?.[name]?.[key] ?? value, value);
      }
      apply(name);
    }
    drawControls();
    save();
    status.textContent = 'Тема загружена из JSON.';
  } catch {
    status.textContent = 'Не удалось прочитать JSON темы.';
  }
  event.target.value = '';
};
let dragMode = false;
function updateSelectionOutline() {
  for (const el of all('[data-draggable]')) el.classList.remove('is-selected');
  if (!dragMode) return;
  for (const el of (nodes[target.value] || [])) {
    if (el.hasAttribute('data-draggable')) el.classList.add('is-selected');
  }
}
for (const [name, list] of Object.entries(nodes)) {
  if (name === 'player') continue;
  for (const el of list) {
    el.setAttribute('data-draggable', name);
    el.addEventListener('pointerdown', event => {
      if (!dragMode || event.button !== 0) return;
      event.preventDefault();
      event.stopPropagation();
      target.value = name;
      tab = 'pos';
      for (const item of all('[data-tab]')) item.setAttribute('aria-pressed', item.dataset.tab === 'pos');
      updateSelectionOutline();
      drawControls();
      const frame = player.getBoundingClientRect();
      const scale = frame.width / player.offsetWidth || 1;
      const startX = event.clientX;
      const startY = event.clientY;
      const initX = state[name]['offset-x'] || 0;
      const initY = state[name]['offset-y'] || 0;
      el.classList.add('is-dragging');
      el.setPointerCapture(event.pointerId);
      const onMove = mv => {
        state[name]['offset-x'] = Math.round(normalize('offset-x', initX + (mv.clientX - startX) / scale, initX));
        state[name]['offset-y'] = Math.round(normalize('offset-y', initY + (mv.clientY - startY) / scale, initY));
        apply(name);
      };
      const onUp = () => {
        el.classList.remove('is-dragging');
        el.removeEventListener('pointermove', onMove);
        el.removeEventListener('pointerup', onUp);
        el.removeEventListener('pointercancel', onUp);
        drawControls();
        save();
      };
      el.addEventListener('pointermove', onMove);
      el.addEventListener('pointerup', onUp);
      el.addEventListener('pointercancel', onUp);
    });
  }
}
pick('#drag-toggle').onclick = () => {
  dragMode = !dragMode;
  document.body.classList.toggle('drag-mode', dragMode);
  pick('#drag-toggle').setAttribute('aria-pressed', String(dragMode));
  updateSelectionOutline();
  status.textContent = dragMode ? 'Режим перетаскивания: тяните любой блок мышью.' : 'Обычный режим предпросмотра.';
};
new ResizeObserver(fit).observe(canvas);
for (const name of Object.keys(state)) apply(name);
drawControls();
