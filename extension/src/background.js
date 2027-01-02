// İndirmeleri Kepçe'ye aktarır. Kepçe "aldım" demeden tarayıcıdaki indirme iptal edilmez.
if (typeof importScripts === "function") importScripts("rules.js");

const api = globalThis.browser ?? globalThis.chrome;
const HOST = "io.github.joseph3460.kepce";
const Rules = globalThis.KepceRules;

const settings = () => api.storage.local.get(Rules.DEFAULTS);

// Uygulamaya ileti yollar; köprü kurulu değilse { ok: false } döner.
async function send(message) {
  try {
    return (await api.runtime.sendNativeMessage(HOST, message)) ?? { ok: false };
  } catch (error) {
    return { ok: false, missing: true, error: "Kepçe'ye ulaşılamadı. Uygulamayı bir kez açıp yeniden dene." };
  }
}

async function describe(url, extra, cookieStoreId) {
  const query = { url };
  if (cookieStoreId) query.storeId = cookieStoreId;
  const cookies = await api.cookies.getAll(query).catch(() => []);
  return { type: "download", url, cookie: Rules.cookieHeader(cookies), userAgent: navigator.userAgent, ...extra };
}

// --- Form (POST) yanıtlarını tanımak için son istekler ---

const postUrls = new Map();
api.webRequest.onBeforeRequest.addListener(
  (request) => {
    const now = Date.now();
    for (const [url, time] of postUrls) if (now - time > 60000) postUrls.delete(url);
    if (request.method === "GET") postUrls.delete(request.url);
    else postUrls.set(request.url, now);
  },
  { urls: ["http://*/*", "https://*/*"], types: ["main_frame", "sub_frame"] }
);

// --- Oynatıcıların istediği yayın listeleri ---

const session = api.storage.session; // Chrome arka planı uyutur; liste orada kaybolmasın
let seen = null; // { url, tab, page, time } en yeni başta; page: yayını isteyen sayfa

async function loadSeen() {
  seen ??= (await session?.get({ seen: [] }))?.seen ?? [];
  return seen;
}

api.webRequest.onHeadersReceived.addListener(
  (request) => {
    const type = request.responseHeaders?.find((h) => h.name.toLowerCase() === "content-type")?.value;
    if (request.statusCode >= 400 || !Rules.isManifest(request.url, type)) return;
    loadSeen().then((list) => {
      seen = [{ url: request.url, tab: request.tabId, page: request.documentUrl || request.originUrl || request.initiator || "",
               time: Date.now() }, ...list.filter((s) => s.url !== request.url)].slice(0, 40);
      session?.set({ seen });
    });
  },
  { urls: ["http://*/*", "https://*/*"], types: ["xmlhttprequest", "media", "other"] },
  ["responseHeaders"]
);

async function fetchManifest(url) {
  try {
    const reply = await fetch(url, { credentials: "include", signal: AbortSignal.timeout(4000) });
    return reply.ok ? Rules.readManifest((await reply.text()).slice(0, 2e6)) : null;
  } catch {
    return null;
  }
}

// Tıklanan videonun süresine uyan yayın listesini ve oynatıcıda seçili sesi bulur; yoksa boş metin.
async function findManifest(tabId, senderUrl, listed, duration, requests, since) {
  const list = await loadSeen();
  // Zen sekmeyi bildirmeyebilir; o zaman yayını isteyen siteye bakılır.
  const host = Rules.hostOf(senderUrl);
  const near = list.filter((s) => (tabId !== undefined && s.tab === tabId) || (host && Rules.hostOf(s.page) === host));
  // Aynı sitede önce açılmış sayfanın (ör. önceki bölüm) yayını karışmasın.
  const fresh = near.filter((s) => s.time >= since);
  const mine = fresh.length || listed.length ? fresh : near;
  const recent = [...new Set([...listed, ...mine.map((s) => s.url)])].slice(0, 10).map((url) => ({ url }));
  const read = await Promise.all(
    recent.map(async ({ url }) => {
      const info = await fetchManifest(url);
      if (!info) return { url, master: false, duration: 0 };
      if (info.master && !info.duration && info.variant)
        info.duration = (await fetchManifest(new URL(info.variant, url).href))?.duration || 0;
      return { url, ...info };
    })
  );
  const { url, others } = Rules.chooseStream(read, duration);
  const info = read.find((m) => m.url === url) || {};
  return { url, others, info, ...Rules.audioChoice(url, info, requests) };
}

// Zen, iletinin geldiği sekmeyi bildirmeyebilir; tıklanan sekme her zaman öndekidir.
async function tabOf(sender) {
  if (sender.tab) return sender.tab;
  const [tab] = await api.tabs.query({ active: true, lastFocusedWindow: true });
  return tab;
}

async function sendVideo(message, sender) {
  const tab = await tabOf(sender);
  const page = message.page || message.url;
  // Bölüm kesilirken doğrudan dosya da yt-dlp ile alınır.
  const found = message.type === "file" && message.clipEnd !== undefined
    ? { url: message.url }
    : await findManifest(tab?.id, sender.url || message.url, message.manifests || [], message.duration || 0, message.requests || [], message.since || 0);
  const media = found.url;
  if (message.listSounds) {
    const names = Rules.soundNames(found.info || {});
    return names.length > 1 ? { ok: false, ask: names } : { ok: false, error: "Bu yayında seçilecek başka ses yok." };
  }
  let audio = found.track || "", embedded = Boolean(found.embedded);
  if (message.audioChoice) {
    audio = message.audioChoice;
    embedded = !found.info?.dash && Boolean(found.info?.audio?.some((t) => t.name === audio && !t.uri));
  } else if (found.ask?.length && message.quality !== "subs") {
    return { ok: false, ask: found.ask }; // hangi sesin dinlendiği anlaşılmadı
  }
  const subtitle = ["audio", "subs"].includes(message.quality) ? null : message.subtitle;
  const cookies = [];
  // YouTube oturumu paylaşılmaz: hesabın kısıtlanmasına yol açabilir ve herkese açık videoda gerekmez.
  if (!/(^|\.)(youtube\.com|youtu\.be)$/i.test(Rules.hostOf(page)))
    for (const url of new Set([page, media, ...(found.others || [])].filter(Boolean)))
      cookies.push(...(await api.cookies.getAll(tab?.cookieStoreId ? { url, storeId: tab.cookieStoreId } : { url }).catch(() => [])));
  const reply = await send({
    type: "video", url: page, media, title: message.title || "", quality: message.quality || "best",
    audioTrack: audio, audioEmbedded: embedded, others: found.others || [], subtitle: subtitle?.text || "", subtitleLang: subtitle?.lang || "",
    clipStart: message.clipStart || 0, clipEnd: message.clipEnd || 0,
    referer: sender.url || page, userAgent: navigator.userAgent,
    cookies: cookies.map((c) => ({
      domain: c.domain, path: c.path, secure: c.secure, expires: Math.floor(c.expirationDate || 0), name: c.name, value: c.value,
    })),
  });
  return { ...reply, audio, subtitle: subtitle?.label || "" };
}

async function sendFile(message, sender) {
  if (message.clipEnd !== undefined) return sendVideo(message, sender);
  const tab = await tabOf(sender);
  const reply = await send(await describe(message.url, { referer: sender.url || "" }, tab?.cookieStoreId));
  return reply.ok || reply.missing ? reply : sendVideo(message, sender); // doğrudan inmediyse yt-dlp dener
}

// --- İndirme yakalama ---

api.downloads.onCreated.addListener(async (item) => {
  await new Promise((done) => setTimeout(done, 200)); // form isteğinin haberi biraz geç gelebilir
  if (!Rules.shouldCapture(item, await settings(), postUrls)) return;
  const url = item.finalUrl || item.url;
  const message = await describe(
    url,
    { referer: item.referrer || "", mime: item.mime || "", size: Rules.sizeOf(item) },
    item.cookieStoreId
  );
  const reply = await send(message);
  if (!reply.ok) return; // tarayıcı indirmeyi sürdürür

  await api.downloads.cancel(item.id).catch(() => {});
  const [after] = await api.downloads.search({ id: item.id });
  if (after?.state === "complete") await send({ type: "discard", id: reply.id }); // tarayıcı önce bitirdi
  else await api.downloads.erase({ id: item.id });
});

// --- Sağ tık menüsü ---

function createMenu() {
  api.contextMenus.removeAll(() =>
    api.contextMenus.create({ id: "kepce", title: "Kepçe ile indir", contexts: ["link", "image", "video", "audio"] })
  );
}
api.runtime.onInstalled.addListener(createMenu);
api.runtime.onStartup.addListener(createMenu);

api.contextMenus.onClicked.addListener(async (info, tab) => {
  const url = info.linkUrl || info.srcUrl || "";
  const reply = /^https?:/i.test(url)
    ? await send(await describe(url, { referer: info.pageUrl || "" }, tab?.cookieStoreId))
    : { ok: false, error: "Bu öğenin indirilebilir bir linki yok." };
  if (reply.ok) return;
  api.notifications.create({
    type: "basic",
    iconUrl: api.runtime.getURL("icon-128.png"),
    title: "Kepçe indiremedi",
    message: reply.error || "Bilinmeyen hata",
  });
});

// --- Simge: kapalıyken belli olsun ---

const action = api.action ?? api.browserAction;
async function updateBadge() {
  action.setBadgeText({ text: (await settings()).enabled ? "" : "×" });
}
api.storage.onChanged.addListener(updateBadge);
updateBadge();

function handle(message, sender) {
  if (message === "ping") return send({ type: "ping" });
  // Bu kanala yalnızca eklentinin kendi sayfaları yazabilir. Zen sender.tab bilgisini vermeyebiliyor.
  if (!/^https?:/i.test(message?.url || "")) return undefined;
  if (message.type === "video") return sendVideo(message, sender);
  if (message.type === "file") return sendFile(message, sender);
  return undefined;
}

api.runtime.onMessage.addListener((message, sender, respond) => {
  const answer = handle(message, sender);
  answer?.then(respond);
  return answer !== undefined; // yanıt sonra gelecek
});
