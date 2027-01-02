const test = require("node:test");
const assert = require("node:assert/strict");
require("../src/rules.js");
const { timeText, parseTime, readClip, permalink, isManifest, readManifest, pickManifest, mediaChoice, bigEnough, DEFAULTS, shouldCapture, cookieHeader, sizeOf } = globalThis.KepceRules;

const item = { url: "https://site.test/a.zip", referrer: "https://site.test/", state: "in_progress", totalBytes: 5e6, fileSize: -1 };
const capture = (change = {}, settings = {}, posts = new Map()) =>
  shouldCapture({ ...item, ...change }, { ...DEFAULTS, ...settings }, posts);

test("sıradan indirmeyi alır", () => assert.ok(capture()));
test("boyut bilinmiyorsa alır", () => assert.ok(capture({ totalBytes: -1 })));
test("küçük dosya tarayıcıda kalır", () => assert.ok(!capture({ totalBytes: 1000 })));
test("kapalıyken almaz", () => assert.ok(!capture({}, { enabled: false })));
test("gizli pencerede almaz", () => assert.ok(!capture({ incognito: true })));
test("başka eklentinin indirmesine karışmaz", () => assert.ok(!capture({ byExtensionId: "x" })));
test("blob ve data adreslerini almaz", () => {
  assert.ok(!capture({ url: "blob:https://site.test/1" }));
  assert.ok(!capture({ url: "data:text/plain,a" }));
});
test("eski geçmiş kaydını almaz", () => assert.ok(!capture({ state: "complete" })));
test("form yanıtını almaz", () => assert.ok(!capture({}, {}, new Map([[item.url, 1]]))));
test("hariç tutulan site ve alt alanları", () => {
  assert.ok(!capture({}, { excluded: ["site.test"] }));
  assert.ok(!capture({ url: "https://cdn.baska.test/a.zip" }, { excluded: ["site.test"] })); // sayfası hariç
  assert.ok(!capture({ url: "https://dl.site.test/a", referrer: "" }, { excluded: ["site.test"] }));
  assert.ok(capture({ url: "https://kotusite.test/a", referrer: "" }, { excluded: ["site.test"] }));
});
test("yönlendirilen adrese bakar", () => assert.ok(!capture({ finalUrl: "blob:x" })));
test("video kaynağı seçimi", () => {
  const page = "https://video.test/izle";
  assert.deepEqual(mediaChoice({ currentSrc: "https://a.b/f.mp4" }, page), { kind: "file", url: "https://a.b/f.mp4" });
  assert.equal(mediaChoice({ currentSrc: "blob:https://video.test/1" }, page).url, page);
  assert.equal(mediaChoice({ currentSrc: "https://a.b/liste.m3u8?x=1" }, page).kind, "video");
  assert.equal(mediaChoice({ currentSrc: "https://a.b/f.mp4", mediaKeys: {} }, page).kind, "protected");
});
test("süre okunur ve yazılır", () => {
  for (const [text, s] of [["12:30", 750], ["1:02:03", 3723], ["90", 90], [" 0:05 ", 5], ["75:00", 4500]]) assert.equal(parseTime(text), s);
  for (const bad of ["", "12:70", "1:75:00", "abc", "-5", "1:2:3:4", "12.30"]) assert.equal(parseTime(bad), -1);
  assert.equal(timeText(750.9), "12:30");
  assert.equal(timeText(3723), "1:02:03");
  assert.equal(timeText(5), "0:05");
});
test("bölüm kutuları", () => {
  assert.deepEqual(readClip("0:10", "0:20"), { start: 10, end: 20 });
  assert.deepEqual(readClip("0:10", ""), { start: 10, end: 0 });
  assert.deepEqual(readClip("", "0:20"), { start: 0, end: 20 });
  for (const [a, b] of [["", ""], ["0:20", "0:10"], ["0:20", "0:20"], ["x", "0:10"], ["", "0:00"]]) assert.ok(readClip(a, b).error, a + "|" + b);
});
test("akıştaki gönderinin adresi", () => {
  const links = ["https://x.com/kisi", "https://baska.test/status/1", "https://x.com/kisi/status/42"];
  assert.equal(permalink(links, "https://x.com/home"), "https://x.com/kisi/status/42");
  assert.equal(permalink(["https://x.com/kisi"], "https://x.com/home"), "https://x.com/home");
});
test("yayın listesini tanır", () => {
  assert.ok(isManifest("https://a.b/master.m3u8?t=1"));
  assert.ok(isManifest("https://a.b/x", "application/vnd.apple.mpegurl"));
  assert.ok(!isManifest("https://a.b/m3u8.ts", "video/mp2t"));
});
test("yayın listesini okur", () => {
  assert.deepEqual(readManifest("#EXTM3U\n#EXTINF:4.5,\na.ts\n#EXTINF:3,\nb.ts\n"), { master: false, duration: 7.5, variant: "" });
  const master = readManifest("#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=1\n720/liste.m3u8\n");
  assert.equal(master.variant, "720/liste.m3u8");
  assert.equal(readManifest('<MPD mediaPresentationDuration="PT1H2M3.5S">').duration, 3723.5);
  assert.equal(readManifest("<html>"), null);
});
test("reklamı değil, izlenen videoyu seçer", () => {
  const ad = { url: "reklam", master: true, duration: 15 };
  const film = { url: "film", master: true, duration: 600 };
  const variant = { url: "film-720", master: false, duration: 600 };
  assert.equal(pickManifest([ad, variant, film], 601), "film");
  assert.equal(pickManifest([ad], 601), "");
  assert.equal(pickManifest([{ url: "canli", master: true, duration: 0 }], 0), "canli");
  assert.equal(pickManifest([], 10), "");
});
test("oynatıcıda seçili sesi bulur", () => {
  const { pickAudio } = KepceRules;
  const master = "https://a.b/1/master.m3u8?t=1";
  const { audio, variant } = readManifest(`#EXTM3U
#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID="a",NAME="Türkçe",LANGUAGE="tur",DEFAULT=YES,URI="a0/s.m3u8"
#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID="a",NAME="English [Original], 2",URI="a1/s.m3u8"
#EXT-X-MEDIA:TYPE=SUBTITLES,GROUP-ID="s",NAME="Türkçe",URI="s.m3u8"
#EXT-X-STREAM-INF:BANDWIDTH=1,AUDIO="a"
v0/s.m3u8
`);
  assert.deepEqual(audio.map((a) => a.name), ["Türkçe", "English [Original], 2"]);
  const pick = (...r) => pickAudio(master, variant, audio, r);
  assert.equal(pick("https://a.b/1/v0/", "https://a.b/1/a1/s.m3u8", "https://a.b/1/a0/"), "English [Original], 2");
  assert.equal(pick("https://a.b/1/v0/", "https://a.b/1/a0/", "https://a.b/1/a1/"), "Türkçe"); // geri dönülmüş
  assert.equal(pick("https://a.b/1/v0/"), "");
  const together = [{ name: "tr", uri: "tr.m3u8" }, { name: "en", uri: "en.m3u8" }]; // aynı klasör ayırt ettirmez
  assert.equal(pickAudio(master, "v.m3u8", together, ["https://a.b/1/"]), "");
  assert.equal(pickAudio(master, "v.m3u8", together, ["https://a.b/1/", "https://a.b/1/en.m3u8"]), "en");
});
test("ses listesini video sanmaz", () => {
  const { chooseStream } = KepceRules;
  const sound = { url: "https://a.b/tr/s.m3u8", ...readManifest("#EXTM3U\n#EXTINF:600,\nparca.aac\n") };
  const video = { url: "https://a.b/v/s.m3u8", ...readManifest("#EXTM3U\n#EXTINF:600,\nparca.ts\n") };
  // Ana listenin süresi okunamasa da içindeki listeden anlaşılır
  const master = { url: "https://a.b/ana.m3u8", ...readManifest('#EXTM3U\n#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID="a",NAME="tr",URI="tr/s.m3u8"\n#EXT-X-STREAM-INF:BANDWIDTH=1,AUDIO="a"\nv/s.m3u8\n') };
  assert.deepEqual(chooseStream([sound, video, master], 600), { url: master.url, others: [] });
  assert.deepEqual(chooseStream([sound, master], 600), { url: master.url, others: [] });
  assert.deepEqual(chooseStream([sound, video], 600), { url: video.url, others: [sound.url] }); // ana liste görülmedi
  const other = { url: "https://a.b/x/s.m3u8", master: false, duration: 600 };
  assert.deepEqual(chooseStream([other, video, { ...video, url: "reklam", duration: 15 }], 600), { url: other.url, others: [video.url] });
  assert.deepEqual(chooseStream([], 600), { url: "", others: [] });
});
test("hangi sesin istendiği anlaşılmıyorsa sorar", () => {
  const { audioChoice } = KepceRules;
  const master = "https://a.b/1/ana.m3u8";
  const read = (...tracks) => readManifest("#EXTM3U\n" + tracks.map(([name, uri]) =>
    `#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID="a",NAME="${name}"${uri ? `,URI="${uri}"` : ""}\n`).join("") + '#EXT-X-STREAM-INF:BANDWIDTH=1,AUDIO="a"\nv/s.m3u8\n');
  const choice = (info, ...requests) => audioChoice(master, info, requests);
  const apart = read(["tr", "tr/s.m3u8"], ["en", "en/s.m3u8"]);
  assert.deepEqual(choice(apart, "https://a.b/1/en/", "https://a.b/1/tr/"), { track: "en", embedded: false, ask: [] });
  assert.deepEqual(choice(apart), { track: "", embedded: false, ask: ["tr", "en"] });
  const together = read(["tr", "tr.m3u8"], ["en", "en.m3u8"]); // oynatıcı eski sese dönünce listeyi yeniden istemez
  assert.deepEqual(choice(together, "https://a.b/1/", "https://a.b/1/en.m3u8", "https://a.b/1/tr.m3u8").ask, ["tr", "en"]);
  assert.equal(choice(together, "https://a.b/1/", "https://a.b/1/en.m3u8").track, "en");
  const inside = read(["tr", ""], ["en", "en/s.m3u8"]); // dublaj görüntünün içinde
  assert.deepEqual(choice(inside, "https://a.b/1/v/"), { track: "tr", embedded: true, ask: [] });
  assert.deepEqual(choice(inside, "https://a.b/1/en/").ask, ["tr", "en"]);
  assert.deepEqual(choice(read(["tr", "tr/s.m3u8"])), { track: "", embedded: false, ask: [] });
  const dash = readManifest('<MPD mediaPresentationDuration="PT5S"><AdaptationSet contentType="audio" lang="tur"><Representation/></AdaptationSet>'
    + '<AdaptationSet contentType="video"></AdaptationSet><AdaptationSet lang="eng"><Representation mimeType="audio/mp4"/></AdaptationSet></MPD>');
  assert.deepEqual(choice(dash), { track: "", embedded: false, ask: ["tur", "eng"] });
});
test("yayındaki sesleri listeler", () => {
  const { soundNames } = KepceRules;
  assert.deepEqual(soundNames({ audio: [{ name: "tr" }, { name: "en" }, { name: "tr" }] }), ["tr", "en"]);
  assert.deepEqual(soundNames({}), []);
});
test("altyazıyı yazar ve bölüme göre kaydırır", () => {
  const { toVtt } = KepceRules;
  const cues = [{ startTime: 1, endTime: 2.5, text: "Merhaba\n\n--> dünya" }, { startTime: 3700, endTime: 3702, text: "son" }];
  assert.equal(toVtt(cues), "WEBVTT\n\n00:00:01.000 --> 00:00:02.500\nMerhaba\n→ dünya\n\n01:01:40.000 --> 01:01:42.000\nson\n");
  assert.equal(toVtt(cues, 2, 10), "WEBVTT\n\n00:00:00.000 --> 00:00:00.500\nMerhaba\n→ dünya\n");
  assert.equal(toVtt([]), "");
});
test("simge oynatıcı düğmeleriyle birlikte kaybolur", () => {
  const { iconShown } = KepceRules;
  assert.ok(iconShown({ idleMs: 100 }));
  assert.ok(!iconShown({ idleMs: 3000 }));
  assert.ok(iconShown({ idleMs: 3000, paused: true }));
  assert.ok(iconShown({ idleMs: 3000, held: true })); // menüsü açık veya fare üstünde
  assert.ok(iconShown({ idleMs: 3000, audio: true })); // ses çubuğu hep görünür
});
test("küçük videoda düğme yok", () => {
  assert.ok(!bigEnough("VIDEO", { width: 120, height: 68 }));
  assert.ok(bigEnough("VIDEO", { width: 640, height: 360 }));
  assert.ok(bigEnough("AUDIO", { width: 300, height: 54 }));
});
test("boyut", () => {
  assert.equal(sizeOf({ totalBytes: -1, fileSize: 7 }), 7);
  assert.equal(sizeOf({}), -1);
});
test("çerez sırası", () =>
  assert.equal(cookieHeader([{ name: "a", value: "1", path: "/" }, { name: "b", value: "2", path: "/x" }]), "b=2; a=1"));
