// Büyük video ve seslerin üstünde "İndir" düğmesi gösterir. Her çerçevede çalışır.
(() => {
  const api = globalThis.browser ?? globalThis.chrome;
  const Rules = globalThis.KepceRules;
  let settings = null;
  let media = null; // düğmenin ait olduğu öğe
  let host = null;
  let menu = null;
  let button = null;
  let hideTimer = 0;
  let busy = false;

  const refresh = () => api.storage.local.get(Rules.DEFAULTS).then((s) => (settings = s));
  refresh();
  api.storage.onChanged.addListener(refresh);

  // Sayfanın güvenlik kuralları <style> etiketini engelleyebilir; stiller tek tek verilir.
  function el(tag, styles, text) {
    const e = document.createElement(tag);
    for (const [name, value] of Object.entries(styles)) e.style.setProperty(name, value);
    if (text) e.textContent = text;
    return e;
  }

  const buttonStyle = {
    all: "initial", display: "block", "box-sizing": "border-box", cursor: "pointer", color: "#fff",
    background: "#12776f", font: "600 13px/1.3 system-ui, sans-serif", padding: "7px 12px", "border-radius": "8px",
    "box-shadow": "0 2px 8px rgba(0,0,0,.45)", "text-align": "left", "white-space": "nowrap",
  };

  function makeButton(text, onClick, extra = {}) {
    const b = el("button", { ...buttonStyle, ...extra }, text);
    b.type = "button";
    b.addEventListener("focus", () => b.style.setProperty("outline", "2px solid #ffd166"));
    b.addEventListener("blur", () => b.style.removeProperty("outline"));
    b.addEventListener("click", (event) => {
      event.preventDefault();
      event.stopPropagation();
      if (event.isTrusted) onClick(); // sayfa kendi kendine indirme başlatamasın
    });
    return b;
  }

  function build() {
    host = el("div", { all: "initial", position: "fixed", "z-index": "2147483647", display: "none" });
    host.id = "kepce-dugme";
    const root = host.attachShadow({ mode: "closed" });
    button = makeButton("⬇ İndir", choose);
    menu = el("div", { display: "none", "margin-top": "6px", gap: "4px", "flex-direction": "column" });
    root.append(button, menu);
    // Düğmeye basmak oynatıcıyı durdurmasın.
    for (const type of ["pointerdown", "mousedown", "mouseup", "pointerup", "dblclick"])
      host.addEventListener(type, (event) => event.stopPropagation());
    document.documentElement.append(host);
  }

  function say(text, seconds = 0) {
    button.textContent = text;
    if (seconds) setTimeout(() => !busy && button && (button.textContent = "⬇ İndir"), seconds * 1000);
  }

  async function request(message) {
    busy = true;
    menu.style.setProperty("display", "none");
    say("Kepçe'ye gönderiliyor…");
    const reply = await api.runtime.sendMessage(message).catch(() => null);
    busy = false;
    say(reply?.ok ? "✓ Kepçe'ye eklendi" : reply?.error || "Kepçe'ye ulaşılamadı", 5);
    scheduleHide(5000);
  }

  function choose() {
    if (busy) return;
    const choice = Rules.mediaChoice(media, location.href);
    if (choice.kind === "protected") return say("Bu yayın kopya korumalı", 4);
    if (choice.kind === "file") return request({ type: "file", url: choice.url });
    const open = menu.style.getPropertyValue("display") === "none";
    menu.style.setProperty("display", open ? "flex" : "none");
    if (!open) return;
    menu.replaceChildren(
      ...Rules.QUALITIES.filter(([id]) => media.tagName === "VIDEO" || id === "audio").map(([quality, label]) =>
        makeButton(label, () => request({ type: "video", url: choice.url, title: document.title, quality }), {
          background: "#22303a",
        })
      )
    );
    place();
  }

  function place() {
    const box = media.getBoundingClientRect();
    const width = host.offsetWidth || 90;
    const left = Math.min(box.right, innerWidth) - width - 12;
    host.style.setProperty("left", Math.max(4, left) + "px");
    host.style.setProperty("top", Math.max(4, box.top + (media.tagName === "AUDIO" ? -36 : 12)) + "px");
  }

  function hide() {
    if (!host || busy) return;
    host.style.setProperty("display", "none");
    menu.style.setProperty("display", "none");
    media = null;
  }

  function scheduleHide(ms = 2500) {
    clearTimeout(hideTimer);
    hideTimer = setTimeout(() => (menu?.style.getPropertyValue("display") === "flex" ? scheduleHide() : hide()), ms);
  }

  function show(target) {
    if (!host || !host.isConnected) build();
    if (media !== target) {
      media = target;
      menu.style.setProperty("display", "none");
      button.textContent = "⬇ İndir";
    }
    host.style.setProperty("display", "block");
    place();
    scheduleHide();
  }

  // Oynatıcılar videonun üstünü başka öğelerle kapladığı için imleç konumu öğelerin alanıyla karşılaştırılır.
  let last = 0;
  document.addEventListener(
    "mousemove",
    (event) => {
      const now = performance.now();
      if (now - last < 100 || busy) return;
      last = now;
      if (!settings?.enabled || !settings.videoButton || Rules.isExcluded(location.href, settings.excluded)) return hide();
      if (event.composedPath().includes(host)) return scheduleHide();
      const target = [...document.querySelectorAll("video, audio[controls]")].find((m) => {
        const box = m.getBoundingClientRect();
        return Rules.bigEnough(m.tagName, box) && event.clientX >= box.left && event.clientX <= box.right &&
          event.clientY >= box.top && event.clientY <= box.bottom;
      });
      if (target) show(target);
    },
    { capture: true, passive: true }
  );
  document.addEventListener("scroll", () => media && !busy && place(), { capture: true, passive: true });
})();
