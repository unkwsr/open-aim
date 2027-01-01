(() => {
  if (window.__aimCommunitySkins) return;
  window.__aimCommunitySkins = true;
  const api = window.__aimDesktop?.skins;
  if (!api || typeof api.community !== "function") return;

  const WEAPON_NAMES = { classic: "Classic", shorty: "Shorty", frenzy: "Frenzy", ghost: "Ghost",
    bandit: "Bandit", sheriff: "Sheriff", stinger: "Stinger", spectre: "Spectre", bucky: "Bucky",
    judge: "Judge", bulldog: "Bulldog", guardian: "Guardian", warden: "Warden", phantom: "Phantom",
    vandal: "Vandal", marshal: "Marshal", outlaw: "Outlaw", operator: "Operator", ares: "Ares",
    odin: "Odin", melee: "Melee" };
  const placeholder = "data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='480' height='270'%3E%3Crect width='480' height='270' fill='%23141a22'/%3E%3Ctext x='240' y='142' font-size='18' text-anchor='middle' fill='%236b7686'%3ESkin preview%3C/text%3E%3C/svg%3E";
  const size = (bytes) => (bytes < 1000000 ? Math.ceil(bytes / 1000) + " KB" : (bytes / 1000000).toFixed(1) + " MB");

  const state = { filter: "all", query: "", sort: "name" };
  const byName = (a, b) => a.name.localeCompare(b.name, "en", { sensitivity: "base" });
  const SORTS = {
    name: byName,
    big: (a, b) => (b.bytes - a.bytes) || byName(a, b),
    small: (a, b) => (a.bytes - b.bytes) || byName(a, b),
    variants: (a, b) => ((b.variants || 0) - (a.variants || 0)) || byName(a, b),
  };
  const SORT_OPTIONS = [["name", "Sort: Name"], ["big", "Sort: Biggest"], ["small", "Sort: Smallest"], ["variants", "Sort: Most variants"]];
  let page = null, grid = null, chipsNode = null, statusNode = null, searchNode = null, sourceNode = null, sortNode = null;
  let tabButton = null, deactivated = null;
  let catalog = null;
  let loading = false, notice = "";
  let transfer = null;
  const photos = new Map();
  let observer = null;
  let modal = null, modalCancel = null, busyLocal = false, installButton = null;

  const make = (tag, className, text) => {
    const node = document.createElement(tag);
    if (className) node.className = className;
    if (text !== undefined) node.textContent = text;
    return node;
  };
  const installedSet = () => new Set((window.__aimFolderSkins || []).map((skin) => skin.id));
  const applyList = (list) => {
    window.__aimFolderSkins = list;
    window.__aimRefreshSkins?.(list);
  };
  const isCatalogSkin = (skin) => skin?.source === "catalog";
  function badgeFor(skin, installed) {
    if (skin.local) return skin.origin === "community"
      ? ["Community", "esk-badge-community"] : ["Local", "esk-badge-local"];
    if (skin.official) return ["Official", "esk-badge-official"];
    if (skin.source === "catalog" || skin.source === "github") return ["Community", "esk-badge-community"];
    if (installed) return ["Installed", ""];
    return null;
  }

  function allSkins() {
    const local = (catalog?.localSkins || []).map((skin) => ({ ...skin, local: true }));
    const localIds = new Set(local.map((skin) => skin.id));
    return [...local, ...(catalog?.skins || []).filter((skin) => !localIds.has(skin.id))];
  }

  function filtered() {
    const query = state.query.trim().toLowerCase();
    return allSkins().filter((skin) =>
      (state.filter === "all" || skin.weapon === state.filter) &&
      (!query || (skin.name + " " + skin.weapon + " " + skin.id).toLowerCase().includes(query)))
      .sort(SORTS[state.sort] || byName);
  }

  function cardFor(skin, installed) {
    const card = make("article", "esk-card");
    card.dataset.id = skin.id;
    const shot = make("div", "esk-shot");
    const img = make("img");
    img.alt = "";
    img.decoding = "async";
    img.loading = "lazy";
    img.draggable = false;
    const cached = photos.get(skin.tree);
    img.src = cached?.url || placeholder;
    if (skin.hasPreview) img.dataset.shot = skin.id;
    shot.append(img);
    const badge = badgeFor(skin, installed);
    if (badge) shot.append(make("i", "esk-badge" + (badge[1] ? " " + badge[1] : ""), badge[0]));
    const meta = make("div", "esk-meta");
    meta.append(make("b", "", skin.name));
    const facts = [WEAPON_NAMES[skin.weapon] || skin.weapon, skin.variants ? skin.variants + " variants" : "", size(skin.bytes)];
    if (skin.author) facts.push("by " + skin.author);
    meta.append(make("small", "", facts.filter(Boolean).join(" · ")));
    const names = Array.isArray(skin.variantNames) ? skin.variantNames : [];
    if (names.length) meta.append(make("small", "esk-variants",
      names.slice(0, 4).join(" · ") + (names.length > 4 ? " +" + (names.length - 4) + " more" : "")));
    const act = make("div", "esk-actions");
    if (skin.local) {
      const open = make("button", "esk-btn is-on", "Open in Collection");
      open.type = "button";
      open.dataset.open = skin.weapon;
      const remove = make("button", "esk-btn esk-uninstall", "Uninstall");
      remove.type = "button";
      remove.dataset.uninstall = skin.id;
      act.append(open, remove);
    } else if (transfer?.id === skin.id) {
      const bar = make("progress", "esk-bar");
      bar.max = 100;
      bar.value = transfer.percent;
      const btn = make("button", "esk-btn is-busy", "Downloading " + transfer.percent + "% · Cancel");
      btn.type = "button";
      btn.dataset.cancel = skin.id;
      act.append(bar, btn);
    } else if (installed) {
      const btn = make("button", "esk-btn is-on", "Open in Collection");
      btn.type = "button";
      btn.dataset.open = skin.weapon;
      act.append(btn);
    } else if (catalog?.canDownload) {
      const btn = make("button", "esk-btn", "Download · " + size(skin.bytes));
      btn.type = "button";
      btn.dataset.download = skin.id;
      act.append(btn);
    } else {
      act.append(make("span", "esk-state", "Community pack"));
    }
    card.append(shot, meta, act);
    return card;
  }

  function statusText(count) {
    if (loading) return "Loading community skins...";
    if (catalog?.offline) return "Could not load community skins. Check your connection and press Retry.";
    if (notice) return notice;
    const all = allSkins().length;
    const part = state.filter === "all" ? "" : " · " + (WEAPON_NAMES[state.filter] || state.filter);
    return count + " of " + all + " community skins" + part;
  }

  function renderGrid() {
    if (!page || !grid) return;
    const installed = installedSet();
    const list = filtered();
    grid.replaceChildren(...list.map((skin) => cardFor(skin, installed.has(skin.id))));
    if (!list.length && catalog && !catalog.offline)
      grid.append(make("p", "esk-empty", allSkins().length ? "No skins match this search." : "No community skins are available right now."));
    if (statusNode) statusNode.textContent = statusText(list.length);
    watchPhotos();
  }

  function renderSource() {
    if (!sourceNode) return;
    sourceNode.replaceChildren();
    if (catalog?.repo) {
      sourceNode.append("Community skins in CustomSkins on GitHub · " + catalog.repo +
        (catalog.commit ? " @ " + catalog.commit.slice(0, 8) : "") + " ");
      const link = make("a", "", "View on GitHub");
      link.href = "https://github.com/" + catalog.repo + "/tree/" + encodeURIComponent(catalog.branch || "main") + "/CustomSkins";
      link.target = "_blank";
      link.rel = "noopener noreferrer";
      sourceNode.append(link);
    } else if (catalog?.catalogUrl) {
      sourceNode.append("Community skins from catalog.json.");
    }
  }

  function renderChips() {
    if (!chipsNode) return;
    const skins = allSkins();
    const weapons = [...new Set(skins.map((skin) => skin.weapon))]
      .sort((a, b) => (WEAPON_NAMES[a] || a).localeCompare(WEAPON_NAMES[b] || b));
    if (state.filter !== "all" && !weapons.includes(state.filter)) state.filter = "all";
    const items = [["all", "All", skins.length], ...weapons.map((w) => [w, WEAPON_NAMES[w] || w, skins.filter((skin) => skin.weapon === w).length])];
    chipsNode.replaceChildren(...items.map(([id, label, count]) => {
      const b = make("button", "esk-chip" + (state.filter === id ? " is-on" : ""), label + " · " + count);
      b.type = "button";
      b.setAttribute("role", "tab");
      b.setAttribute("aria-selected", String(state.filter === id));
      b.dataset.filter = id;
      return b;
    }));
  }

  function watchPhotos() {
    observer?.disconnect();
    if (!page || !grid) return;
    const targets = grid.querySelectorAll("img[data-shot]");
    if (!targets.length) return;
    observer = new IntersectionObserver((entries) => {
      for (const { target, isIntersecting } of entries) {
        if (!isIntersecting) continue;
        observer.unobserve(target);
        const skin = allSkins().find((item) => item.id === target.dataset.shot);
        if (!skin) continue;
        if (!photos.has(skin.tree)) {
          const photo = {};
          photos.set(skin.tree, photo);
          photo.ready = api.communityPreview(skin.id).then((bytes) => {
            if (bytes?.length) photo.url = URL.createObjectURL(new Blob([bytes], { type: "image/png" }));
            else photos.delete(skin.tree);
          }).catch(() => photos.delete(skin.tree));
        }
        const photo = photos.get(skin.tree);
        photo.ready.then(() => { if (target.isConnected && photo.url) target.src = photo.url; });
      }
    });
    targets.forEach((img) => observer.observe(img));
  }

  async function load(force = false) {
    if (loading) return;
    loading = true;
    notice = "";
    renderGrid();
    try {
      const result = await api.community(force);
      catalog = result || { skins: [], offline: true, canDownload: false };
    } catch {
      if (!catalog) catalog = { skins: [], offline: true, canDownload: false };
    }
    if (!Array.isArray(catalog.localSkins)) catalog.localSkins = [];
    loading = false;
    if (page) { renderChips(); renderSource(); renderGrid(); }
  }

  async function download(id) {
    if (transfer || !catalog?.canDownload) return;
    const skin = catalog.skins.find((item) => item.id === id);
    if (!skin) return;
    const fromCatalog = isCatalogSkin(skin);
    if (fromCatalog ? typeof api.catalogDownload !== "function" : typeof api.download !== "function") return;
    transfer = { id, name: skin.name, percent: 0 };
    notice = "";
    renderGrid();
    try {
      const result = fromCatalog ? await api.catalogDownload(id) : await api.download(id);
      if (result?.cancelled) { transfer = null; renderGrid(); return; }
      if (result?.error || result?.ok === false) {
        transfer = null; notice = result?.error || "Could not download this skin."; renderGrid(); return;
      }
      if (result?.list) applyList(result.list);
      if (fromCatalog) {
        const local = result?.local || {
          id, name: result?.name || skin.name, weapon: result?.weapon || skin.weapon,
          variants: result?.variants ?? skin.variants, variantNames: result?.variantNames || [],
          bytes: result?.rawBytes ?? result?.bytes ?? skin.bytes, hasPreview: result?.hasPreview ?? skin.hasPreview,
          tree: "local:" + id, local: true, origin: "community", installed: true,
          sha256: result?.sha256 || skin.sha256, packChecksum: result?.packChecksum || skin.packChecksum,
          author: result?.author || skin.author,
        };
        if (!catalog) catalog = { skins: [], localSkins: [] };
        catalog.localSkins = [local, ...(catalog.localSkins || []).filter((item) => item.id !== id)];
      }
      transfer = null;
      notice = skin.name + " is in your Collection.";
      renderGrid();
    } catch {
      transfer = null;
      notice = "Could not download this skin. Try again.";
      renderGrid();
    }
  }

  function closeModal() {
    modal?.remove();
    modal = null;
    modalCancel = null;
  }

  function showModal(meta) {
    closeModal();
    const back = make("div", "esk-modal-back");
    back.setAttribute("role", "dialog");
    back.setAttribute("aria-modal", "true");
    back.setAttribute("aria-label", "Install local skin");
    const box = make("div", "esk-modal");
    const titleRow = make("div", "esk-modal-title");
    titleRow.append(make("h2", "", meta.name), make("i", "esk-badge esk-badge-local", "Local"));
    const facts = make("dl", "esk-facts");
    const add = (key, value, cls) => facts.append(make("dt", "", key), make("dd", cls || "", value));
    add("Skin ID", meta.id, "esk-mono");
    add("Weapon", WEAPON_NAMES[meta.weapon] || meta.weapon);
    add("Variants", String(meta.variants || 0));
    add("Size", size(meta.rawBytes) + " · " + (meta.files || 0) + " files · package " + size(meta.archiveBytes));
    add("SHA-256", meta.sha256, "esk-mono esk-sha");
    if (meta.packChecksum) add("Pack checksum", meta.packChecksum, "esk-mono");
    const note = make("p", "esk-modal-note",
      "Local skins are data-only. They stay on this PC. GitHub updates never change or remove them. You can uninstall them anytime.");
    const error = make("p", "esk-modal-error", "");
    error.hidden = true;
    const actions = make("div", "esk-modal-actions");
    const cancel = make("button", "esk-btn", "Cancel");
    cancel.type = "button";
    const install = make("button", "esk-btn is-on", "Install skin");
    install.type = "button";
    actions.append(cancel, install);
    box.append(titleRow, facts, note, error, actions);
    back.append(box);
    modal = back;
    modalCancel = () => { closeModal(); api.localCancel?.(meta.token); return true; };
    cancel.addEventListener("click", () => modalCancel?.());
    back.addEventListener("click", (event) => { if (event.target === back) modalCancel?.(); });
    install.addEventListener("click", async () => {
      if (install.dataset.close) { closeModal(); return; }
      if (install.disabled) return;
      install.disabled = true;
      cancel.disabled = true;
      install.textContent = "Installing...";
      let result;
      try {
        result = await api.localInstall(meta.token);
      } catch {
        result = { ok: false, error: "Could not install this skin." };
      }
      if (!result?.ok) {
        error.hidden = false;
        error.textContent = result?.error || "Could not install this skin.";
        install.disabled = false;
        install.textContent = "Close";
        install.dataset.close = "1";
        cancel.textContent = "Close";
        cancel.disabled = false;
        return;
      }
      if (result.list) applyList(result.list);
      const local = { id: meta.id, name: meta.name, weapon: meta.weapon, variants: meta.variants,
        variantNames: meta.variantNames || [], bytes: meta.rawBytes, hasPreview: meta.hasPreview,
        tree: "local:" + meta.id, local: true, origin: "local", installed: true,
        sha256: meta.sha256, packChecksum: meta.packChecksum || null };
      if (!catalog) catalog = { skins: [], localSkins: [] };
      catalog.localSkins = [local, ...(catalog.localSkins || []).filter((skin) => skin.id !== meta.id)];
      closeModal();
      notice = meta.name + " is in your Collection.";
      renderGrid();
    });
    document.body.append(back);
    install.focus();
  }

  async function inspectLocal(input) {
    if (busyLocal || !api.localInspect) return;
    let filePath = null;
    if (typeof input === "string") filePath = input;
    else if (input) {
      try { filePath = api.pathForFile?.(input) || input.path || null; } catch { filePath = null; }
      if (!filePath) { notice = "Could not read that file. Use the Install .ovskin button."; renderGrid(); return; }
      if (!/\.ovskin$/i.test(filePath) && !/\.ovskin$/i.test(input.name || "")) { notice = "Pick an .ovskin file."; renderGrid(); return; }
    }
    busyLocal = true;
    notice = "";
    if (installButton) { installButton.disabled = true; installButton.textContent = "Checking..."; }
    renderGrid();
    try {
      const result = await api.localInspect(filePath || undefined);
      renderGrid();
      if (result?.cancelled) return;
      if (!result?.ok) { notice = result?.error || "Could not read the skin package."; renderGrid(); return; }
      showModal(result);
    } catch {
      notice = "Could not read the skin package.";
      renderGrid();
    } finally {
      busyLocal = false;
      if (installButton) { installButton.disabled = false; installButton.textContent = "Install .ovskin"; }
    }
  }

  async function uninstallLocal(id) {
    if (!api.localUninstall) return;
    const skin = (catalog?.localSkins || []).find((item) => item.id === id);
    notice = "";
    try {
      const result = await api.localUninstall(id);
      if (!result?.ok) { notice = result?.error || "Could not uninstall this skin."; renderGrid(); return; }
      if (result.list) applyList(result.list);
      catalog.localSkins = (catalog.localSkins || []).filter((item) => item.id !== id);
      photos.delete("local:" + id);
      notice = (skin?.name || id) + " was uninstalled.";
      renderGrid();
    } catch { notice = "Could not uninstall this skin."; renderGrid(); }
  }

  api.onProgress?.(({ id, done, total }) => {
    if (transfer?.id !== id || !total) return;
    transfer.percent = Math.max(0, Math.min(100, Math.floor(100 * done / total)));
    const btn = grid?.querySelector('[data-cancel="' + id + '"]');
    if (btn) btn.textContent = "Downloading " + transfer.percent + "% · Cancel";
    const bar = btn?.parentElement?.querySelector(".esk-bar");
    if (bar) bar.value = transfer.percent;
  });

  function open() {
    if (page) return;
    page = make("section", "esk");
    page.setAttribute("aria-label", "Community Skins");
    const head = make("header", "esk-head");
    head.append(make("span", "esk-kicker", "Community"));
    head.append(make("h1", "", "Skin Workshop"));
    statusNode = make("p", "esk-status", "");
    head.append(statusNode);
    const tools = make("div", "esk-tools");
    searchNode = make("input", "esk-search");
    searchNode.type = "search";
    searchNode.placeholder = "Search skins...";
    searchNode.setAttribute("aria-label", "Search community skins");
    searchNode.addEventListener("input", () => { state.query = searchNode.value; notice = ""; renderGrid(); });
    const refresh = make("button", "esk-refresh", "Refresh");
    refresh.type = "button";
    refresh.addEventListener("click", () => load(true));
    sortNode = make("select", "esk-sort");
    sortNode.setAttribute("aria-label", "Sort skins");
    for (const [value, label] of SORT_OPTIONS) {
      const option = make("option", "", label);
      option.value = value;
      sortNode.append(option);
    }
    sortNode.value = state.sort;
    sortNode.addEventListener("change", () => { state.sort = sortNode.value; notice = ""; renderGrid(); });
    installButton = make("button", "esk-install", "Install .ovskin");
    installButton.type = "button";
    installButton.dataset.install = "1";
    installButton.title = "Install a .ovskin file from this PC";
    tools.append(searchNode, sortNode, installButton, refresh);
    chipsNode = make("div", "esk-chips");
    chipsNode.setAttribute("role", "tablist");
    chipsNode.setAttribute("aria-label", "Weapon filter");
    sourceNode = make("p", "esk-source", "");
    head.append(tools, chipsNode, sourceNode);
    const scroll = make("div", "esk-scroll");
    grid = make("div", "esk-grid");
    scroll.append(grid);
    page.addEventListener("click", (event) => {
      const button = event.target.closest("button");
      if (!button || !page.contains(button)) return;
      if (button.dataset.filter) { state.filter = button.dataset.filter; notice = ""; renderChips(); renderGrid(); return; }
      if (button.dataset.open) { close(); window.__aimOpenCollection?.(button.dataset.open); return; }
      if (button.dataset.download) { download(button.dataset.download); return; }
      if (button.dataset.cancel) { api.cancel?.(button.dataset.cancel); return; }
      if (button.dataset.install) { inspectLocal(); return; }
      if (button.dataset.uninstall) { uninstallLocal(button.dataset.uninstall); return; }
    });
    const hasFiles = (event) => [...(event.dataTransfer?.types || [])].includes("Files");
    page.addEventListener("dragover", (event) => {
      if (!hasFiles(event)) return;
      event.preventDefault();
      event.dataTransfer.dropEffect = "copy";
      page.classList.add("is-drop");
    });
    page.addEventListener("dragleave", (event) => {
      if (!page.contains(event.relatedTarget)) page.classList.remove("is-drop");
    });
    page.addEventListener("drop", (event) => {
      if (!hasFiles(event)) return;
      event.preventDefault();
      page.classList.remove("is-drop");
      const file = event.dataTransfer.files?.[0];
      if (file) inspectLocal(file);
    });
    page.append(head, scroll);
    document.body.append(page);
    deactivated = [...document.querySelectorAll(".hall-tabs .hall-tab.is-active")].filter((b) => b !== tabButton);
    for (const b of deactivated) b.classList.remove("is-active");
    tabButton?.classList.add("is-active");
    renderChips();
    renderSource();
    renderGrid();
    if (!catalog && !loading) load();
  }

  function close() {
    if (modal) modalCancel?.();
    if (!page) return;
    observer?.disconnect();
    page.remove();
    page = null; grid = null; chipsNode = null; statusNode = null; searchNode = null; sourceNode = null; sortNode = null; installButton = null;
    tabButton?.classList.remove("is-active");
    for (const b of deactivated || []) if (b.isConnected) b.classList.add("is-active");
    deactivated = null;
  }

  function mountTab() {
    const nav = document.querySelector(".hall-topnav .hall-tabs");
    if (!nav) return;
    if (tabButton && tabButton.isConnected) return;
    const settings = [...nav.querySelectorAll(".hall-tab")].find((b) =>
      /settings/i.test(window.__aimLang?.sourceText?.(b) ?? b.textContent));
    tabButton = document.createElement("button");
    tabButton.type = "button";
    tabButton.className = "hall-tab esk-tab";
    tabButton.textContent = "Skin Workshop";
    tabButton.addEventListener("click", (event) => { event.stopPropagation(); page ? close() : open(); });
    const collection = nav.querySelector(".es-col-tab");
    nav.insertBefore(tabButton, collection ? collection.nextSibling : (settings || null));
    nav.addEventListener("click", (event) => {
      if (event.target.closest(".hall-tab") && !event.target.closest(".esk-tab")) close();
    }, true);
  }

  function check() {
    mountTab();
    if (page && (!document.querySelector(".hall-root") || document.querySelector(".al-trainer-shell.al-session-active"))) close();
  }

  addEventListener("keydown", (event) => {
    if (event.key !== "Escape" || event.repeat) return;
    if (modal) { modalCancel?.(); return; }
    if (page) close();
  });
  addEventListener("dragover", (event) => { if ([...(event.dataTransfer?.types || [])].includes("Files")) event.preventDefault(); });
  addEventListener("drop", (event) => { if ([...(event.dataTransfer?.types || [])].includes("Files")) event.preventDefault(); });
  let queued = false;
  window.__aimWatchPage?.(() => {
    if (queued) return;
    queued = true;
    requestAnimationFrame(() => { queued = false; check(); });
  }, { subtree: true, childList: true });
  check();
})();
