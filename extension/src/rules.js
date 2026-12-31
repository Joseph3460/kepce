// Karar kuralları. Tarayıcı API'si kullanmaz; node ile test edilir.
(function (root) {
  const DEFAULTS = { enabled: true, videoButton: true, minSize: 1024 * 1024, excluded: [] };

  function hostOf(url) {
    try {
      return new URL(url).hostname;
    } catch {
      return "";
    }
  }

  function isExcluded(url, excluded) {
    const host = hostOf(url);
    return host !== "" && excluded.some((site) => host === site || host.endsWith("." + site));
  }

  // Bilinen boyut; bilinmiyorsa -1.
  function sizeOf(item) {
    return Math.max(item.totalBytes ?? -1, item.fileSize ?? -1, 0) || -1;
  }

  // Tarayıcının başlattığı indirmeyi Kepçe devralsın mı?
  function shouldCapture(item, settings, postUrls) {
    const url = item.finalUrl || item.url;
    if (!settings.enabled || item.incognito || item.byExtensionId) return false;
    if (item.state && item.state !== "in_progress") return false;
    if (!/^https?:/i.test(url)) return false; // blob:, data: yalnızca tarayıcıda var
    if (postUrls.has(url) || postUrls.has(item.url)) return false; // form yanıtı yeniden istenemez
    if (isExcluded(url, settings.excluded) || isExcluded(item.referrer || "", settings.excluded)) return false;
    const size = sizeOf(item);
    return size < 0 || size >= settings.minSize;
  }

  // RFC 6265: yolu uzun olan çerez önce gelir.
  function cookieHeader(cookies) {
    return [...cookies]
      .sort((a, b) => (b.path || "").length - (a.path || "").length)
      .map((c) => (c.name ? c.name + "=" + c.value : c.value))
      .join("; ");
  }

  const QUALITIES = [
    ["best", "İndir (en iyi kalite)"],
    ["1080", "İndir (1080p)"],
    ["720", "İndir (720p)"],
    ["audio", "Yalnızca ses (MP3)"],
    ["subs", "Yalnızca altyazı"],
  ];

  // 750 -> "12:30", 3723 -> "1:02:03"
  function timeText(seconds) {
    const s = Math.max(0, Math.floor(seconds));
    const two = (n) => String(n).padStart(2, "0");
    const h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60;
    return h ? `${h}:${two(m)}:${two(s % 60)}` : `${m}:${two(s % 60)}`;
  }

  // "12:30", "1:02:03", "90" -> saniye; bozuksa -1
  function parseTime(text) {
    const m = /^(?:(?:(\d{1,2}):)?(\d{1,3}):)?(\d{1,5})$/.exec(text.trim());
    if (!m || (m[2] && +m[3] > 59) || (m[1] && +m[2] > 59)) return -1;
    return (+m[1] || 0) * 3600 + (+m[2] || 0) * 60 + +m[3];
  }

  // Kutulardan bölümü çıkarır: { start, end } veya { error }. Boş son, "sonuna kadar" demektir (0).
  function readClip(from, to) {
    const start = from.trim() ? parseTime(from) : 0;
    const end = to.trim() ? parseTime(to) : 0;
    if (start < 0 || end < 0) return { error: "Süreyi 12:30 gibi yaz." };
    if (!start && !end) return { error: "Başı veya sonu işaretle." };
    if (to.trim() && end <= start) return { error: "Son, baştan sonra olmalı." };
    return { start, end };
  }

  // Küçük önizleme ve reklam videolarında düğme çıkmasın.
  function bigEnough(tag, box) {
    return tag === "AUDIO" ? box.width >= 150 && box.height >= 20 : box.width >= 160 && box.height >= 90;
  }

  // Kaynak doğrudan bir dosyaysa onu Kepçe'nin kendisi, değilse sayfayı yt-dlp indirir.
  function mediaChoice(media, pageUrl) {
    if (media.mediaKeys) return { kind: "protected" };
    const url = media.currentSrc || media.src || "";
    const playlist = /\.(m3u8|mpd)(\?|#|$)/i.test(url);
    if (/^https?:/i.test(url) && !playlist) return { kind: "file", url };
    return { kind: "video", url: pageUrl };
  }

  function onScreen(box, width, height) {
    return box.bottom > 45 && box.right > 45 && box.top < height - 45 && box.left < width - 45;
  }

  // Akıştaki gönderinin kendi adresi; bulunamazsa sayfanın adresi.
  function permalink(links, pageUrl) {
    const post = /\/(status|p|reel|reels|video|videos|shorts|comments|posts|clip|pin)\/[^/?#]+|\/watch\/?\?/i;
    const host = hostOf(pageUrl);
    return links.find((link) => hostOf(link) === host && post.test(link)) || pageUrl;
  }

  // --- Oynatıcının istediği yayın listeleri (HLS / DASH) ---

  function isManifest(url, contentType = "") {
    return /\.(m3u8|mpd)(\?|#|$)/i.test(url) || /mpegurl|dash\+xml/i.test(contentType);
  }

  // Ana listedeki ayrı ses kanalları: { name, uri }
  function audioTracks(text) {
    return [...text.matchAll(/^#EXT-X-MEDIA:(.*)$/gm)]
      .map(([, line]) => Object.fromEntries([...line.matchAll(/([A-Z0-9-]+)=(?:"([^"]*)"|([^,]*))/g)].map((m) => [m[1], m[2] ?? m[3]])))
      .filter((a) => a.TYPE === "AUDIO" && a.URI && a.NAME)
      .map((a) => ({ name: a.NAME, uri: a.URI }));
  }

  const bare = (url) => url.split(/[?#]/)[0];
  const folderOf = (url) => bare(url).replace(/[^/]*$/, "");

  // Oynatıcının o an dinlettiği ses: listesi veya parçaları en son istenen kanal. Anlaşılmıyorsa boş.
  // requests: sayfanın istediği adresler ve klasörler, en yeni başta.
  function pickAudio(master, variant, tracks, requests) {
    if (tracks.length < 2) return "";
    const full = tracks.map((t) => bare(new URL(t.uri, master).href));
    const folders = full.map(folderOf);
    const shared = (f) => folders.filter((x) => x === f).length > 1 || f === folderOf(new URL(variant || "", master).href);
    for (const request of requests) {
      const i = full.findIndex((url, n) => url === request || (folders[n] === request && !shared(folders[n])));
      if (i >= 0) return tracks[i].name;
    }
    return "";
  }

  // Ekrandaki altyazıyı WebVTT metnine çevirir; bölüm iniyorsa (start, end) zamanları kaydırır.
  function toVtt(cues, start = 0, end = 0) {
    const time = (s) => {
      const ms = Math.round(s * 1000), two = (n) => String(n).padStart(2, "0");
      return `${two(Math.floor(ms / 3600000))}:${two(Math.floor(ms / 60000) % 60)}:${two(Math.floor(ms / 1000) % 60)}.${String(ms % 1000).padStart(3, "0")}`;
    };
    const lines = [];
    for (const cue of cues) {
      const from = Math.max(cue.startTime, start), to = end ? Math.min(cue.endTime, end) : cue.endTime;
      const text = (cue.text || "").replace(/-->/g, "→").split(/\r?\n/).filter((l) => l.trim()).join("\n");
      if (text && Number.isFinite(to) && to > from) lines.push(`${time(from - start)} --> ${time(to - start)}\n${text}\n`);
    }
    return lines.length ? "WEBVTT\n\n" + lines.join("\n") : "";
  }

  // Yayın listesinin metninden süreyi ve ana liste olup olmadığını çıkarır.
  function readManifest(text) {
    if (/<MPD[\s>]/.test(text)) {
      const t = /mediaPresentationDuration="P(?:(\d+)D)?T?(?:(\d+)H)?(?:(\d+)M)?(?:([\d.]+)S)?"/.exec(text);
      const [, d = 0, h = 0, m = 0, s = 0] = t || [];
      return { master: true, duration: +d * 86400 + +h * 3600 + +m * 60 + +s, variant: "" };
    }
    if (!text.trimStart().startsWith("#EXTM3U")) return null;
    if (text.includes("#EXT-X-STREAM-INF")) {
      const variant = /#EXT-X-STREAM-INF[^\n]*\n(?:#[^\n]*\n|\s*\n)*([^#\s][^\n]*)/.exec(text);
      return { master: true, duration: 0, variant: variant ? variant[1].trim() : "", audio: audioTracks(text) };
    }
    let duration = 0;
    for (const [, seconds] of text.matchAll(/#EXTINF:([\d.]+)/g)) duration += +seconds;
    return { master: false, duration, variant: "" };
  }

  // Videonun süresiyle uyuşan listeyi, eşitlikte ana listeyi (bütün kaliteler) seçer.
  // manifests yeniden eskiye sıralı: { url, master, duration }. Süre bilinmiyorsa 0.
  function pickManifest(manifests, duration) {
    const fits = (m) => duration > 0 && m.duration > 0 && Math.abs(m.duration - duration) <= Math.max(2, duration * 0.02);
    const known = manifests.filter(fits);
    const unknown = manifests.filter((m) => !duration || !m.duration);
    for (const group of [known, unknown]) {
      const best = group.find((m) => m.master) || group[0];
      if (best) return best.url;
    }
    return "";
  }

  // Simge oynatıcının kendi düğmeleri gibi davranır: video oynarken fare durunca kaybolur.
  const ICON_IDLE_MS = 2500;
  function iconShown({ paused, audio, held, idleMs }) {
    return Boolean(paused || audio || held) || idleMs < ICON_IDLE_MS;
  }

  root.KepceRules = { pickAudio, toVtt, folderOf, bare, iconShown, ICON_IDLE_MS, timeText, parseTime, readClip, QUALITIES, bigEnough, mediaChoice, onScreen, permalink, isManifest, readManifest, pickManifest, DEFAULTS, hostOf, isExcluded, sizeOf, shouldCapture, cookieHeader };
})(globalThis);
