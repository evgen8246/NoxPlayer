const EPISODE_CODE = /(?:^|[^\p{L}\d])(?:s\d{1,3}[ ._-]*)?e\s*0*(\d{1,4})(?![\p{L}\d])/iu;
const EPISODE_AFTER_WORD = /(?:^|[^\p{L}\d])(?:серия|эпизод|episode|ep)[ ._:/-]*0*(\d{1,4})(?![\p{L}\d])/iu;
const EPISODE_BEFORE_WORD = /(?:^|[^\p{L}\d])0*(\d{1,4})(?:-я)?[ ._-]+(?:серия|эпизод|episode)(?![\p{L}\d])/iu;

function episodeInText(text) {
  return Number((text.match(EPISODE_CODE) ||
    text.match(EPISODE_AFTER_WORD) || text.match(EPISODE_BEFORE_WORD))?.[1]) || null;
}

function episodeInUrl(address) {
  try {
    const url = new URL(address);
    for (const key of ["episode", "ep", "seriya"]) {
      const value = url.searchParams.get(key);
      if (/^\d{1,4}$/.test(value) && Number(value) > 0) return Number(value);
    }
    return episodeInText(decodeURIComponent(url.pathname));
  } catch {
    return null;
  }
}

function shortPageTitle(pageTitle) {
  const title = (pageTitle || "")
    .replace(/\s+/g, " ").trim()
    .replace(/^(?:смотреть|watch)\s+/i, "")
    .replace(/(?:\s+онлайн|\s+online)(?:\s.*)?$/i, "")
    .replace(/\s+[|—–-]\s+(?:смотреть|watch)(?!\p{L}).*$/iu, "")
    .split(/\s+\|\s+/, 1)[0].trim();
  const episode = title.match(EPISODE_CODE) || title.match(EPISODE_AFTER_WORD) ||
    title.match(EPISODE_BEFORE_WORD);
  if (!episode) return title || "Видеопоток";

  const before = title.slice(0, episode.index)
    .replace(/(?:\s+\d+\s+сезон|\s+сезон\s+\d+|\s+season\s+\d+)[\s,.:|—–-]*$/i, "")
    .replace(/[\s,.:|—–-]+$/, "");
  const after = title.slice(episode.index + episode[0].length).replace(/^[\s,.:|—–-]+/, "");
  return before || after || "Видеопоток";
}

function streamLabel(tab, stream, index) {
  const episode = episodeInUrl(stream.url) || episodeInText(tab?.title || "") || episodeInUrl(tab?.url);
  const resolution = /^\d{3,4}p$/.test(stream.quality || "") ? stream.quality : "";
  const format = stream.type || (resolution ? "" : stream.quality);
  return {
    title: shortPageTitle(tab?.title),
    details: [`e${episode ?? index + 1}`, format, stream.sourceHost].filter(Boolean).join(" · "),
    usesListPosition: episode === null,
    quality: resolution || "Качество не указано"
  };
}
