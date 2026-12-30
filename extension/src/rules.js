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
  ];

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
      return { master: true, duration: 0, variant: variant ? variant[1].trim() : "" };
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

  root.KepceRules = { QUALITIES, bigEnough, mediaChoice, onScreen, permalink, isManifest, readManifest, pickManifest, DEFAULTS, hostOf, isExcluded, sizeOf, shouldCapture, cookieHeader };
})(globalThis);
