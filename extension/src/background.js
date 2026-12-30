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

// --- İndirme yakalama ---

api.downloads.onCreated.addListener(async (item) => {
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
  if (message.type === "video")
    return send({ type: "video", url: message.url, title: message.title || "", quality: message.quality });
  if (message.type === "file")
    return describe(message.url, { referer: sender.url || "" }, sender.tab?.cookieStoreId).then(send);
  return undefined;
}

api.runtime.onMessage.addListener((message, sender, respond) => {
  const answer = handle(message, sender);
  answer?.then(respond);
  return answer !== undefined; // yanıt sonra gelecek
});
