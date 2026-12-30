const test = require("node:test");
const assert = require("node:assert/strict");
require("../src/rules.js");
const { DEFAULTS, shouldCapture, cookieHeader, sizeOf } = globalThis.KepceRules;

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
test("boyut", () => {
  assert.equal(sizeOf({ totalBytes: -1, fileSize: 7 }), 7);
  assert.equal(sizeOf({}), -1);
});
test("çerez sırası", () =>
  assert.equal(cookieHeader([{ name: "a", value: "1", path: "/" }, { name: "b", value: "2", path: "/x" }]), "b=2; a=1"));
