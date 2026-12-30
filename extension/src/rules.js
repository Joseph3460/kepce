// Karar kuralları. Tarayıcı API'si kullanmaz; node ile test edilir.
(function (root) {
  const DEFAULTS = { enabled: true, minSize: 1024 * 1024, excluded: [] };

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

  root.KepceRules = { DEFAULTS, hostOf, isExcluded, sizeOf, shouldCapture, cookieHeader };
})(globalThis);
