// background.js'i sahte tarayıcı API'siyle çalıştırır: hangi yayının Kepçe'ye gittiğini denetler.
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const source = (name) => fs.readFileSync(path.join(__dirname, "../src", name), "utf8");
const MASTER = '#EXTM3U\n#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID="a",NAME="tr",URI="tr/s.m3u8"\n#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID="a",NAME="en",URI="en/s.m3u8"\n#EXT-X-STREAM-INF:BANDWIDTH=1,AUDIO="a"\nv/s.m3u8\n';
const LIST = "#EXTM3U\n#EXTINF:600,\na.ts\n";

function browser(files) {
  const sent = [], on = {};
  const event = (name) => ({ addListener: (f) => (on[name] = f) });
  let now = 0;
  const api = {
    storage: { local: { get: async (d) => d }, onChanged: event("changed") },
    runtime: { sendNativeMessage: async (_, m) => (sent.push(m), { ok: true }), onInstalled: event("i"), onStartup: event("s"), onMessage: event("message"), getURL: (x) => x },
    cookies: { getAll: async () => [] },
    webRequest: { onBeforeRequest: event("before"), onHeadersReceived: event("headers") },
    downloads: { onCreated: event("created"), cancel: async () => {}, search: async () => [], erase: async () => {} },
    contextMenus: { onClicked: event("menu"), removeAll() {}, create() {} },
    browserAction: { setBadgeText() {} },
    tabs: { query: async () => [{ id: 7 }] },
  };
  const context = vm.createContext({ browser: api, URL, AbortSignal, console, setTimeout, navigator: { userAgent: "Zen" }, Date: { now: () => now },
    fetch: async (url) => ({ ok: url in files, text: async () => files[url] }) });
  vm.runInContext(source("rules.js"), context);
  vm.runInContext(source("background.js"), context);
  return {
    sent, on,
    // Zen sekmeyi bildirmez (-1)
    request: async (time, url, page) => ((now = time), on.headers({ url, tabId: -1, documentUrl: page, statusCode: 200, responseHeaders: [] }), await new Promise(setImmediate)),
    click: (message, page) => new Promise((done) => on.message({ type: "video", quality: "best", duration: 600, url: page, ...message }, { url: page }, done)),
  };
}

const one = "https://site.test/bolum-1", two = "https://site.test/bolum-2";
const files = { "https://cdn.test/1/ana.m3u8": MASTER, "https://cdn.test/1/v/s.m3u8": LIST, "https://cdn.test/2/s.m3u8": LIST };

test("aynı sitedeki önceki sayfanın yayını karışmaz", async () => {
  const b = browser(files);
  await b.request(1000, "https://cdn.test/1/ana.m3u8", one);
  await b.request(5000, "https://cdn.test/2/s.m3u8", two);
  const reply = await b.click({ manifests: ["https://cdn.test/2/s.m3u8"], since: 4000 }, two);
  assert.ok(reply.ok, JSON.stringify(reply));
  assert.equal(b.sent[0].media, "https://cdn.test/2/s.m3u8");
});
test("sayfanın göremediği yayın tarayıcı kaydından bulunur", async () => {
  const b = browser(files);
  await b.request(1000, "https://cdn.test/2/s.m3u8", two);
  await b.click({ manifests: [], since: 500 }, two);
  await b.click({ manifests: [], since: 2000 }, two); // yayını üst sayfa daha önce istemiş
  assert.deepEqual(b.sent.map((m) => m.media), ["https://cdn.test/2/s.m3u8", "https://cdn.test/2/s.m3u8"]);
});
test("seslerin listesi istenince indirme başlamaz", async () => {
  const b = browser(files);
  const reply = await b.click({ manifests: ["https://cdn.test/1/ana.m3u8"], since: 0, listSounds: true }, one);
  assert.deepEqual([...reply.ask], ["tr", "en"]);
  assert.equal(b.sent.length, 0);
});
test("form yanıtı, haberi indirmeden sonra gelse de tarayıcıda kalır", async () => {
  const url = "https://site.test/rapor.zip", item = { id: 1, url, state: "in_progress", totalBytes: 5e6, fileSize: -1 };
  const form = browser({});
  const done = form.on.created(item);
  await new Promise((r) => setTimeout(r, 20)); // tarayıcı yüklüyken haberlerin sırası değişebilir
  form.on.before({ url, method: "POST" });
  await done;
  assert.equal(form.sent.length, 0);
  const plain = browser({});
  await plain.on.created(item);
  assert.equal(plain.sent[0].type, "download");
});
