const api = globalThis.browser ?? globalThis.chrome;
const Rules = globalThis.KepceRules;
const $ = (id) => document.getElementById(id);

(async () => {
  const saved = await api.storage.local.get(Rules.DEFAULTS);
  const [tab] = await api.tabs.query({ active: true, currentWindow: true });
  const host = /^https?:/i.test(tab?.url || "") ? Rules.hostOf(tab.url) : "";

  $("acik").checked = saved.enabled;
  $("video").checked = saved.videoButton;
  $("video").onchange = () => api.storage.local.set({ videoButton: $("video").checked });
  $("site").checked = host !== "" && !Rules.isExcluded(tab.url, saved.excluded);
  $("site").disabled = host === "" || !saved.enabled;
  if (host) $("siteAdi").textContent = host + " sitesinde çalış";

  $("acik").onchange = async () => {
    await api.storage.local.set({ enabled: $("acik").checked });
    $("site").disabled = host === "" || !$("acik").checked;
  };
  $("site").onchange = async () => {
    const { excluded } = await api.storage.local.get(Rules.DEFAULTS);
    // Açarken üst alan adı için konmuş engel de kalkar.
    const rest = excluded.filter((site) => host !== site && !host.endsWith("." + site));
    await api.storage.local.set({ excluded: $("site").checked ? rest : [...rest, host] });
  };

  const reply = await api.runtime.sendMessage("ping");
  $("durum").textContent = reply?.ok ? "Uygulamaya bağlı" : "Uygulama bulunamadı. Kepçe'yi bir kez aç.";
  $("durum").classList.toggle("hata", !reply?.ok);
})();
