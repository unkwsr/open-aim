// duplicate-keybinds-v1: VALORANT-style duplicate keybind warnings.
// Allows binding the same key to multiple actions (e.g. Space for Jump + Walk).
// Shows:
//   - a warning note and slot highlight on every conflicting binding row
//   - a warning dot on agent tabs that contain a conflict
//   - a summary banner at the top of Settings > Controls
//   - a global warning badge on the Settings > Controls tab button (visible from any tab)
(function (root, factory) {
  if (typeof module === "object" && module.exports) module.exports = factory();
  else factory().install(root);
})(globalThis, function () {
  "use strict";
  const STORAGE_KEY = "al-keybinds-v1";
  const AGENT_OF = {
    updraft: "jett", bladestorm: "jett", glide: "jett", tailwind: "jett", cloudburst: "jett",
    highGear: "neon",
    headhunter: "chamber", tourdeforce: "chamber",
    reynaDevour: "reyna", reynaDismiss: "reyna",
    isoDoubleTap: "iso",
    razeBlastPack: "raze", razeShowstopper: "raze",
    cypherTrapwire: "cypher", cypherCage: "cypher", cypherSpycam: "cypher",
  };
  const FALLBACK_LABELS = {
    moveForward: "Move forward", moveBack: "Move back", moveLeft: "Move left", moveRight: "Move right",
    jump: "Jump", crouch: "Crouch", walk: "Walk (quiet)", use: "Use (grab / release rope)",
    fire: "Fire", ads: "Scope", adsZoom2: "Scope 2x zoom", reload: "Reload",
    equipPrimary: "Primary weapon", equipSecondary: "Secondary weapon", equipMelee: "Melee (knife)",
    equipLast: "Equip last used item", inspect: "Inspect",
    updraft: "Updraft", bladestorm: "Blade Storm", glide: "Drift / Glide (hold)",
    tailwind: "Tailwind", cloudburst: "Cloudburst",
    highGear: "High Gear",
    headhunter: "Headhunter", tourdeforce: "Tour de Force",
    reynaDevour: "Devour", reynaDismiss: "Dismiss",
    isoDoubleTap: "Double Tap",
    razeBlastPack: "Blast Pack", razeShowstopper: "Showstopper",
    cypherTrapwire: "Trapwire", cypherCage: "Cyber Cage", cypherSpycam: "Spycam",
    wallSpray: "Wall spray", restart: "Restart round", bigMap: "Map",
    buyMenu: "Buy menu", agentPicker: "Change agent",
  };
  const FALLBACK_KEY_NAMES = {
    Mouse0: "Left mouse", Mouse1: "Middle mouse", Mouse2: "Right mouse",
    Mouse3: "Mouse side 1", Mouse4: "Mouse side 2",
    WheelUp: "Wheel up", WheelDown: "Wheel down",
    Space: "Space", ControlLeft: "Left Ctrl", ControlRight: "Right Ctrl",
    ShiftLeft: "Left Shift", ShiftRight: "Right Shift",
    AltLeft: "Left Alt", AltRight: "Right Alt",
    Enter: "Enter", NumpadEnter: "Numpad Enter", Tab: "Tab",
    Backspace: "Backspace", CapsLock: "Caps Lock", ContextMenu: "Menu",
    ArrowUp: "Up", ArrowDown: "Down", ArrowLeft: "Left", ArrowRight: "Right",
  };

  function defaultAgentShare(a, b) {
    return !!AGENT_OF[a] && !!AGENT_OF[b] && AGENT_OF[a] !== AGENT_OF[b];
  }

  function defaultKeyLabel(code, keyNames) {
    if (!code) return "Unbound";
    const mapped = keyNames?.[code] ?? FALLBACK_KEY_NAMES[code];
    if (mapped) return mapped;
    if (code.startsWith("Key")) return code.slice(3);
    if (code.startsWith("Digit")) return code.slice(5);
    if (code.startsWith("Numpad")) return "Numpad " + code.slice(6);
    if (code.startsWith("Mouse")) return "Mouse " + (Number(code.slice(5)) + 1);
    return code;
  }

  function intentionalShare(a, b, agentShare) {
    if (a === b) return true;
    if ((a === "jump" && b === "glide") || (a === "glide" && b === "jump")) return true;
    return agentShare(a, b);
  }

  function findConflicts(keybinds, opts = {}) {
    const agentShare = opts.agentShare || defaultAgentShare;
    const actionLabel = opts.actionLabel || ((id) => FALLBACK_LABELS[id] || id);
    const keyLabel = opts.keyLabel || ((code) => defaultKeyLabel(code, opts.keyNames));
    const byKey = new Map();
    if (keybinds && typeof keybinds === "object") {
      for (const [action, pair] of Object.entries(keybinds)) {
        if (!Array.isArray(pair)) continue;
        for (let slot = 0; slot < Math.min(2, pair.length); slot++) {
          const code = pair[slot];
          if (typeof code !== "string" || !code) continue;
          let list = byKey.get(code);
          if (!list) { list = []; byKey.set(code, list); }
          list.push({ action, slot });
        }
      }
    }

    const conflictKeys = {};
    const byAction = {};
    const bySlot = {};
    const byGroup = {};

    for (const [code, entries] of byKey.entries()) {
      if (entries.length < 2) continue;
      // Collect every entry that conflicts with at least one other entry on the same key.
      const conflictingEntries = [];
      for (const entry of entries) {
        const others = entries.filter((other) => !intentionalShare(entry.action, other.action, agentShare));
        if (!others.length) continue;
        conflictingEntries.push(entry);
        const slotKey = entry.action + ":" + entry.slot;
        const otherNames = [];
        for (const o of others) {
          if (!otherNames.includes(o.action)) otherNames.push(o.action);
        }
        bySlot[slotKey] = { key: code, keyLabel: keyLabel(code), actions: otherNames };
        let list = byAction[entry.action];
        if (!list) { list = []; byAction[entry.action] = list; }
        let existing = list.find((item) => item.key === code);
        if (!existing) {
          existing = { key: code, keyLabel: keyLabel(code), actions: [], labels: [] };
          list.push(existing);
        }
        for (const o of otherNames) {
          if (!existing.actions.includes(o)) {
            existing.actions.push(o);
            existing.labels.push(actionLabel(o));
          }
        }
        const agent = AGENT_OF[entry.action];
        if (agent) byGroup[agent] = (byGroup[agent] || 0) + 1;
      }
      if (conflictingEntries.length) {
        const actions = [];
        for (const e of conflictingEntries) {
          if (!actions.includes(e.action)) actions.push(e.action);
        }
        conflictKeys[code] = {
          key: code,
          keyLabel: keyLabel(code),
          actions,
          labels: actions.map(actionLabel),
        };
      }
    }

    const keys = Object.values(conflictKeys);
    return {
      byKey: conflictKeys,
      byAction,
      bySlot,
      byGroup,
      keys,
      totalKeys: keys.length,
      totalRows: Object.keys(byAction).length,
    };
  }

  function translate(win, text) {
    try { return win.__aimLang?.t ? win.__aimLang.t(text) : text; } catch { return text; }
  }

  function formatSummaryTitle(conflicts, win) {
    if (!conflicts.totalKeys) return "";
    const header = conflicts.totalKeys === 1
      ? translate(win, "1 duplicate keybind")
      : translate(win, "{} duplicate keybinds").replace("{}", String(conflicts.totalKeys));
    const details = conflicts.keys.map((c) => `${c.keyLabel}: ${c.labels.join(", ")}`).join("; ");
    return `${header}: ${details}`;
  }

  function readKeybinds(win) {
    try {
      const raw = win.localStorage?.getItem(STORAGE_KEY);
      if (raw) {
        const parsed = JSON.parse(raw);
        if (parsed && typeof parsed === "object") return parsed;
      }
    } catch {}
    return win.__aimKeybinds && typeof win.__aimKeybinds === "object" ? win.__aimKeybinds : null;
  }

  function syncDom(win) {
    const doc = win.document;
    if (!doc) return { totalKeys: 0, totalRows: 0, keys: [] };
    const meta = win.__aimKeybindConflictsMeta;
    const actionLabel = (id) => {
      const raw = meta?.actionLabel ? meta.actionLabel(id) : (FALLBACK_LABELS[id] || id);
      return translate(win, raw);
    };
    const keyLabel = (code) => meta?.keyLabel ? meta.keyLabel(code) : defaultKeyLabel(code, win.__aimKeyNames);
    const agentShare = meta?.agentShare || defaultAgentShare;
    const conflicts = findConflicts(readKeybinds(win), { actionLabel, keyLabel, agentShare });
    const summaryTitle = formatSummaryTitle(conflicts, win);

    // 1. Global warning badge on every Settings > Controls tab button (visible from any tab).
    for (const tab of doc.querySelectorAll('[data-tab="controls"]')) {
      if (tab.getAttribute("role") !== "tab") continue;
      let badge = tab.querySelector('[data-role="kb-conflict-tab-badge"]');
      if (conflicts.totalKeys > 0) {
        if (!badge) {
          badge = doc.createElement("span");
          badge.className = "kb-conflict-tab-badge";
          badge.dataset.role = "kb-conflict-tab-badge";
          badge.setAttribute("aria-hidden", "true");
          badge.textContent = "!";
          tab.append(badge);
        }
        badge.title = summaryTitle;
        tab.classList.add("has-kb-conflict");
        tab.setAttribute("data-kb-conflict-count", String(conflicts.totalKeys));
      } else {
        badge?.remove();
        tab.classList.remove("has-kb-conflict");
        tab.removeAttribute("data-kb-conflict-count");
      }
    }

    // 2. Controls panel summary banner, per-row warnings, per-slot highlights, and agent tab dots.
    for (const head of doc.querySelectorAll(".kb-head")) {
      const host = head.parentElement;
      if (!host) continue;
      let banner = host.querySelector('[data-role="kb-conflict-summary"]');
      if (conflicts.totalKeys > 0) {
        if (!banner) {
          banner = doc.createElement("div");
          banner.className = "kb-conflict-banner";
          banner.dataset.role = "kb-conflict-summary";
          banner.setAttribute("role", "alert");
          head.after(banner);
        }
        const heading = conflicts.totalKeys === 1
          ? translate(win, "Duplicate keybind active")
          : translate(win, "{} duplicate keybinds active").replace("{}", String(conflicts.totalKeys));
        const body = conflicts.keys.map((c) => `${c.keyLabel}: ${c.labels.join(", ")}`).join(" | ");
        banner.innerHTML = "";
        const icon = doc.createElement("span");
        icon.className = "kb-conflict-icon";
        icon.setAttribute("aria-hidden", "true");
        icon.textContent = "!";
        const text = doc.createElement("span");
        text.className = "kb-conflict-text";
        const strong = doc.createElement("b");
        strong.textContent = heading;
        const detail = doc.createElement("small");
        detail.textContent = `${body}. ${translate(win, "Both actions will trigger when pressed.")}`;
        text.append(strong, detail);
        banner.append(icon, text);
      } else {
        banner?.remove();
      }
    }

    for (const row of doc.querySelectorAll("[data-action-row]")) {
      const action = row.dataset.actionRow;
      const items = conflicts.byAction[action];
      const textWrap = row.querySelector(".hall-field-text");
      let note = row.querySelector('[data-role="kb-conflict"]');
      if (items && items.length) {
        row.classList.add("has-conflict");
        if (!note && textWrap) {
          note = doc.createElement("small");
          note.className = "kb-conflict-note";
          note.dataset.role = "kb-conflict";
          note.setAttribute("role", "alert");
          textWrap.append(note);
        }
        if (note) {
          const prefix = translate(win, "Also bound to");
          note.textContent = "! " + items.map((i) => `${i.keyLabel}: ${prefix} ${i.labels.join(", ")}`).join(" | ");
        }
      } else {
        row.classList.remove("has-conflict");
        note?.remove();
      }
      for (const cap of row.querySelectorAll("[data-slot]")) {
        const hit = !!conflicts.bySlot[cap.dataset.slot];
        cap.classList.toggle("is-conflict", hit);
        if (hit) cap.setAttribute("data-conflict", "1");
        else cap.removeAttribute("data-conflict");
      }
    }

    for (const agentTab of doc.querySelectorAll(".kb-agent-tabs .kb-at[data-agent]")) {
      const has = !!conflicts.byGroup[agentTab.dataset.agent];
      agentTab.classList.toggle("has-conflict", has);
      let dot = agentTab.querySelector('[data-role="kb-agent-conflict"]');
      if (has && !dot) {
        dot = doc.createElement("i");
        dot.className = "kb-agent-conflict";
        dot.dataset.role = "kb-agent-conflict";
        dot.setAttribute("aria-hidden", "true");
        dot.textContent = "!";
        agentTab.append(dot);
      } else if (!has) {
        dot?.remove();
      }
    }

    return conflicts;
  }

  function install(win) {
    if (win.__aimKeybindConflictsInstalled) return;
    win.__aimKeybindConflictsInstalled = true;
    const run = () => syncDom(win);
    const soon = () => {
      win.setTimeout(run, 25);
      win.setTimeout(run, 220);
    };
    win.__aimSyncKeybindConflicts = run;
    win.addEventListener?.("storage", (e) => {
      if (!e || e.key === STORAGE_KEY || e.key === null) soon();
    });
    win.document?.addEventListener?.("click", soon, true);
    win.document?.addEventListener?.("keydown", soon, true);
    win.document?.addEventListener?.("keyup", soon, true);
    if (win.document?.readyState === "loading") {
      win.document.addEventListener("DOMContentLoaded", soon, { once: true });
    } else {
      soon();
    }
  }

  return { STORAGE_KEY, AGENT_OF, findConflicts, syncDom, install };
});
