// Görünen her videonun sağ üstüne küçük bir indirme simgesi koyar. Her çerçevede çalışır.
(() => {
  const api = globalThis.browser ?? globalThis.chrome;
  const Rules = globalThis.KepceRules;
  const badges = new Map(); // medya öğesi -> { box, icon, menu, busy }
  let settings = null;
  let layer = null;
  let shadowHosts = [];
  let lastDeepScan = 0;

  // Oynatıcının son istekleri: yayın listelerinin adresi, parçaların klasörü. Seçili sesi bulmaya yarar.
  // Tarayıcının kendi listesi 250 istekte dolduğu için ayrıca izlenir.
  const requests = new Set();
  const manifests = new Set(); // yayın listelerinin tam adresi; sonradan açılan (ör. altyazılı) yayın en sonda
  new PerformanceObserver((list) => {
    for (const { name } of list.getEntries()) {
      if (!name.startsWith("http")) continue;
      if (Rules.isManifest(name)) manifests.delete(name), manifests.add(name);
      for (const key of [Rules.folderOf(name), Rules.isManifest(name) && Rules.bare(name)]) {
        if (key) requests.delete(key), requests.add(key); // en yeni sonda
      }
    }
    for (const old of manifests) {
      if (manifests.size <= 20) break;
      manifests.delete(old);
    }
    for (const old of requests) {
      if (requests.size <= 100) break;
      requests.delete(old);
    }
  }).observe({ type: "resource", buffered: true });

  // Ekranda görünen ve tamamı yüklenmiş altyazı.
  function shownSubtitle(media, clip) {
    for (const element of media.querySelectorAll("track")) {
      const track = element.track;
      if (track.mode !== "showing" || element.readyState !== 2 || !["subtitles", "captions"].includes(track.kind)) continue;
      const text = Rules.toVtt([...(track.cues || [])], clip.clipStart, clip.clipEnd);
      if (text && text.length < 400000) return { text, lang: track.language, label: track.label || track.language || "var" };
    }
    return null;
  }

  const refresh = () => api.storage.local.get(Rules.DEFAULTS).then((s) => ((settings = s), update()));
  api.storage.onChanged.addListener(refresh);

  // Sayfanın güvenlik kuralları <style> etiketini engelleyebilir; stiller tek tek verilir.
  function el(tag, styles, text) {
    const e = document.createElement(tag);
    for (const [name, value] of Object.entries(styles)) e.style.setProperty(name, value);
    if (text) e.textContent = text;
    return e;
  }

  function makeButton(label, styles, onClick) {
    const b = el("button", {
      all: "initial", "box-sizing": "border-box", cursor: "pointer", color: "#fff", "text-align": "left",
      font: "600 13px/1.3 system-ui, sans-serif", "border-radius": "8px", "box-shadow": "0 1px 5px rgba(0,0,0,.5)", ...styles,
    });
    b.type = "button";
    b.setAttribute("aria-label", label);
    b.addEventListener("focus", () => b.matches(":focus-visible") && b.style.setProperty("outline", "2px solid #ffd166"));
    b.addEventListener("blur", () => b.style.removeProperty("outline"));
    b.addEventListener("click", (event) => {
      event.preventDefault();
      event.stopPropagation();
      if (event.isTrusted) onClick(); // sayfa kendi kendine indirme başlatamasın
    });
    return b;
  }

  function arrow() {
    const NS = "http://www.w3.org/2000/svg";
    const svg = document.createElementNS(NS, "svg");
    const path = document.createElementNS(NS, "path");
    for (const [k, v] of Object.entries({ viewBox: "0 0 24 24", width: "18", height: "18" })) svg.setAttribute(k, v);
    for (const [k, v] of Object.entries({
      d: "M12 4v10M7.5 10l4.5 4.5L16.5 10M5 19h14", fill: "none", stroke: "#fff", "stroke-width": "2.4",
      "stroke-linecap": "round", "stroke-linejoin": "round",
    })) path.setAttribute(k, v);
    svg.append(path);
    return svg;
  }

  function item(text, onClick) {
    const b = makeButton(text, { display: "block", background: "#22303a", padding: "8px 12px", "white-space": "nowrap" }, onClick);
    b.textContent = text;
    return b;
  }

  function note(badge, text, seconds) {
    const line = el("div", {
      all: "initial", display: "block", color: "#fff", background: "#22303a", padding: "8px 12px", "border-radius": "8px",
      font: "600 13px/1.35 system-ui, sans-serif", "max-width": "260px", "box-shadow": "0 1px 5px rgba(0,0,0,.5)",
    }, text);
    line.setAttribute("role", "status");
    openMenu(badge, [line]);
    clearTimeout(badge.timer);
    if (seconds) badge.timer = setTimeout(() => closeMenu(badge), seconds * 1000);
  }

  function openMenu(badge, children) {
    clearTimeout(badge.timer);
    badge.menu.replaceChildren(...children);
    badge.menu.style.setProperty("display", "flex");
    badge.icon.style.setProperty("opacity", "1");
  }

  function closeMenu(badge) {
    badge.pinned = false;
    badge.menu.style.setProperty("display", "none");
    badge.icon.style.setProperty("opacity", "0.8");
  }

  // Fare videonun üstünde oynayınca görünür, durunca soluklaşıp gider.
  function fade(media, badge) {
    clearTimeout(badge.fadeTimer);
    const idleMs = performance.now() - badge.movedAt;
    const held = badge.busy || badge.hovered || isOpen(badge) || badge.icon.matches(":focus-visible");
    const shown = Rules.iconShown({ paused: media.paused, audio: media.tagName === "AUDIO", held, idleMs });
    badge.box.style.setProperty("opacity", shown ? "1" : "0");
    badge.box.style.setProperty("pointer-events", shown ? "auto" : "none"); // görünmezken tıklamayı videoya bırakır
    if (shown && idleMs < Rules.ICON_IDLE_MS) badge.fadeTimer = setTimeout(() => fade(media, badge), Rules.ICON_IDLE_MS - idleMs + 20);
  }

  let lastPointer = "";
  function onPointer(event) {
    const place = event.screenX + "," + event.screenY;
    if (event.type === "pointermove" && place === lastPointer) return; // sayfa kayınca tarayıcının ürettiği sahte hareket
    lastPointer = place;
    for (const [media, badge] of badges) {
      const r = media.getBoundingClientRect();
      if (event.clientX < r.left || event.clientX > r.right || event.clientY < r.top || event.clientY > r.bottom) continue;
      badge.movedAt = performance.now();
      fade(media, badge);
    }
  }

  const isOpen = (badge) => badge.menu.style.getPropertyValue("display") !== "none";

  async function request(media, badge, message) {
    message = { ...message, requests: [...requests].reverse(), subtitle: shownSubtitle(media, message) };
    badge.busy = true;
    note(badge, message.listSounds ? "Sesler aranıyor…" : "Kepçe'ye gönderiliyor…");
    const reply = await api.runtime.sendMessage(message).catch(() => null);
    badge.busy = false;
    if (reply?.ask?.length) return askSound(media, badge, message, reply.ask);
    const chosen = [reply?.audio && "Ses: " + reply.audio, reply?.subtitle && "Altyazı: " + reply.subtitle].filter(Boolean);
    note(badge, reply?.ok ? ["✓ Kepçe'ye eklendi", ...chosen].join(" · ") : reply?.error || "Kepçe'ye ulaşılamadı", 5);
  }

  // Seçili ses anlaşılmadı: kullanıcı seçer.
  function askSound(media, badge, message, names) {
    const choose = (name) => {
      const chosen = { ...message, listSounds: false, audioChoice: name };
      if (message.listSounds) openChoices(media, badge, chosen);
      else request(media, badge, chosen);
    };
    openMenu(badge, [heading("Hangi sesle insin?"), ...names.slice(0, 12).map((name) => item(Rules.soundLabel(name), () => choose(name)))]);
  }

  function heading(text) {
    const line = el("div", {
      all: "initial", display: "block", color: "#ffd166", background: "#22303a", padding: "8px 12px", "border-radius": "8px",
      font: "600 13px/1.35 system-ui, sans-serif", "box-shadow": "0 1px 5px rgba(0,0,0,.5)",
    }, text);
    line.setAttribute("role", "status");
    return line;
  }

  function toggle(media, badge) {
    if (badge.busy) return;
    if (isOpen(badge)) return closeMenu(badge);
    for (const other of badges.values()) if (!other.busy) closeMenu(other);
    const choice = Rules.mediaChoice(media, location.href);
    if (choice.kind === "protected") return note(badge, "Bu yayın kopya korumalı, indirilemez.", 5);
    const message = {
      type: choice.kind,
      url: choice.url,
      page: Rules.permalink(linksAround(media), location.href),
      title: document.title,
      // Bu çerçevenin istediği yayın listeleri, en yeni başta.
      manifests: [...manifests].reverse().slice(0, 8),
      since: performance.timeOrigin,
      duration: Number.isFinite(media.duration) ? media.duration : 0,
    };
    openChoices(media, badge, message);
  }

  // Kalite satırları; ses seçildiyse adı en üstte yazar.
  function openChoices(media, badge, message) {
    const audioOnly = media.tagName === "AUDIO";
    const options = Rules.QUALITIES.filter(([id]) =>
      message.type === "file" ? id === "best" : (!audioOnly || id === "audio") && !(message.audioChoice && id === "subs")
    );
    const rows = options.map(([quality, label]) => item(label, () => request(media, badge, { ...message, quality })));
    if (message.duration > 1) rows.push(item("Bir bölümünü indir…", () => openClip(media, badge, message, audioOnly)));
    if (message.audioChoice) rows.unshift(heading("Ses: " + Rules.soundLabel(message.audioChoice)));
    else if (message.type === "video") rows.push(item("Ses dilini seç…", () => request(media, badge, { ...message, listSounds: true })));
    openMenu(badge, rows);
  }

  // Videoyu istenen yere sarıp "Şu an" ile başı ve sonu işaretletir. Sarmak için sayfaya
  // tıklanacağından bu panel dışarı tıklayınca kapanmaz.
  function openClip(media, badge, message, audioOnly) {
    const panel = el("div", {
      all: "initial", display: "flex", "flex-direction": "column", gap: "8px", background: "#22303a", padding: "10px 12px",
      "border-radius": "8px", "box-shadow": "0 1px 5px rgba(0,0,0,.5)", color: "#fff", font: "600 13px/1.35 system-ui, sans-serif",
    });
    const field = (label, value, hint) => {
      const row = el("div", { display: "flex", "align-items": "center", gap: "6px" });
      const input = el("input", {
        all: "initial", "box-sizing": "border-box", width: "92px", padding: "5px 8px", background: "#fff", color: "#111",
        "border-radius": "6px", font: "13px/1.3 system-ui, sans-serif",
      });
      input.value = value;
      input.placeholder = hint;
      input.setAttribute("aria-label", label);
      const now = makeButton(label + ": şu an", { background: "#12776f", padding: "5px 9px", "box-shadow": "none" },
        () => ((input.value = Rules.timeText(media.currentTime)), status("")));
      now.textContent = "Şu an";
      row.append(el("span", { width: "32px" }, label), input, now);
      panel.append(row);
      return input;
    };
    const from = field("Baş", Rules.timeText(media.currentTime), "baştan");
    const to = field("Son", "", "sonuna kadar");
    const warning = el("div", { display: "none", color: "#ffd166", "max-width": "210px" });
    warning.setAttribute("role", "status");
    const status = (text) => {
      warning.textContent = text;
      warning.style.setProperty("display", text ? "block" : "none");
    };
    const submit = (quality) => {
      const clip = Rules.readClip(from.value, to.value);
      if (clip.error) return status(clip.error);
      badge.pinned = false;
      request(media, badge, { ...message, quality, clipStart: clip.start, clipEnd: clip.end });
    };
    const action = (text, quality) => {
      const b = makeButton(text, { background: "#12776f", padding: "7px 12px", "text-align": "center", "box-shadow": "none" },
        () => submit(quality));
      b.textContent = text;
      return b;
    };
    panel.append(warning);
    if (!audioOnly) panel.append(action("Bölümü indir", "best"));
    panel.append(action("Yalnızca sesini indir", "audio"));
    openMenu(badge, [panel]);
    badge.pinned = true;
  }

  // X, Instagram gibi akışlarda her gönderinin kendi adresi vardır.
  function linksAround(media) {
    let node = media;
    while (node) {
      const post = node.closest?.("article, [role=article], [data-testid=tweet]");
      if (post) return [...post.querySelectorAll("a[href]")].map((a) => a.href);
      node = node.getRootNode?.().host;
    }
    return [];
  }

  function addBadge(media) {
    const box = el("div", {
      all: "initial", position: "fixed", display: "none", "flex-direction": "column", "align-items": "flex-end", gap: "6px",
      "pointer-events": "auto", opacity: "1", transition: "opacity .3s",
    });
    const badge = { box, busy: false, timer: 0, movedAt: performance.now(), hovered: false, fadeTimer: 0 };
    badge.icon = makeButton("Videoyu Kepçe ile indir", {
      display: "flex", "align-items": "center", "justify-content": "center", width: "30px", height: "30px",
      background: "#12776f", opacity: "0.8",
    }, () => toggle(media, badge));
    badge.icon.title = "Kepçe ile indir";
    badge.icon.append(arrow());
    badge.icon.addEventListener("mouseenter", () => badge.icon.style.setProperty("opacity", "1"));
    badge.icon.addEventListener("mouseleave", () => !isOpen(badge) && badge.icon.style.setProperty("opacity", "0.8"));
    box.addEventListener("pointerenter", (event) => (badge.hovered = event.pointerType === "mouse"));
    box.addEventListener("pointerleave", () => (badge.hovered = false));
    badge.icon.addEventListener("focus", () => fade(media, badge));
    badge.menu = el("div", { display: "none", "flex-direction": "column", "align-items": "stretch", gap: "4px" });
    box.append(badge.icon, badge.menu);
    layer.root.append(box);
    badges.set(media, badge);
  }

  function ensureLayer() {
    if (!layer) {
      const host = el("div", { all: "initial", position: "fixed", inset: "0", "z-index": "2147483647", "pointer-events": "none" });
      host.id = "kepce-katman";
      layer = { host, root: host.attachShadow({ mode: "closed" }) };
      // Simgeye basmak oynatıcıyı durdurmasın.
      // Süre yazarken de sayfanın kısayolları çalışmasın.
      for (const type of ["pointerdown", "mousedown", "mouseup", "pointerup", "dblclick", "keydown", "keypress", "keyup"])
        host.addEventListener(type, (event) => event.stopPropagation());
    }
    // Tam ekranda yalnızca tam ekran öğesinin içi görünür.
    const full = document.fullscreenElement;
    const parent = full && full.tagName !== "VIDEO" ? full : document.documentElement;
    if (layer.host.parentNode !== parent) parent.append(layer.host);
  }

  function shadowOf(node) {
    return node.openOrClosedShadowRoot ?? globalThis.chrome?.dom?.openOrClosedShadowRoot?.(node) ?? node.shadowRoot;
  }

  // Bazı siteler oynatıcıyı özel öğelerin içine (shadow DOM) gizler.
  function findShadowHosts(root, found = []) {
    for (const node of root.querySelectorAll("*")) {
      if (!node.localName.includes("-")) continue;
      const inner = shadowOf(node);
      if (inner) found.push(inner), findShadowHosts(inner, found);
    }
    return found;
  }

  function findMedia() {
    const now = performance.now();
    if (now - lastDeepScan > 3000) {
      lastDeepScan = now;
      shadowHosts = findShadowHosts(document);
    }
    return [document, ...shadowHosts].flatMap((root) => [...root.querySelectorAll("video, audio[controls]")]);
  }

  function update() {
    const on = settings?.enabled && settings.videoButton && !Rules.isExcluded(location.href, settings.excluded);
    const visible = new Set();
    if (on) {
      for (const media of findMedia()) {
        const area = media.getBoundingClientRect();
        if (!Rules.bigEnough(media.tagName, area) || !Rules.onScreen(area, innerWidth, innerHeight)) continue;
        if (media.checkVisibility && !media.checkVisibility({ visibilityProperty: true, opacityProperty: true })) continue;
        ensureLayer();
        visible.add(media);
        if (!badges.has(media)) addBadge(media);
        const { box } = badges.get(media);
        fade(media, badges.get(media));
        const right = Math.max(0, innerWidth - Math.min(area.right, innerWidth));
        box.style.setProperty("display", "flex");
        box.style.setProperty("right", right + 8 + "px");
        box.style.setProperty("top", Math.max(0, area.top) + 8 + "px");
      }
    }
    for (const [media, badge] of badges) {
      if (visible.has(media)) continue;
      if (media.isConnected) badge.box.style.setProperty("display", "none");
      else badge.box.remove(), badges.delete(media);
    }
  }

  let queued = false;
  const soon = () => {
    if (queued) return;
    queued = true;
    requestAnimationFrame(() => ((queued = false), update()));
  };
  document.addEventListener("scroll", soon, { capture: true, passive: true });
  addEventListener("pointermove", onPointer, { capture: true, passive: true });
  addEventListener("pointerdown", onPointer, { capture: true, passive: true });
  for (const type of ["play", "pause"]) document.addEventListener(type, soon, true);
  addEventListener("resize", soon, { passive: true });
  document.addEventListener("fullscreenchange", soon);
  document.addEventListener("pointerdown", (event) => {
    if (!event.composedPath().includes(layer?.host)) for (const badge of badges.values()) if (!badge.busy && !badge.pinned) closeMenu(badge);
  }, { capture: true, passive: true });
  setInterval(() => document.visibilityState === "visible" && update(), 700);
  refresh();
})();
