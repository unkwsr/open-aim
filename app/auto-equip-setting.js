// auto-equip-v1 (16 Dec 2026): Settings > Controls rows copied from VALORANT's Equipment settings
// (UI_Settings_Strings EquipmentSetting_AutoEquipPrioritization_* / EquipmentSetting_AutoEquipIgnoresMeleeAndAbilities_*).
// Which gun comes back after an ability took it away (Headhunter, Tour de Force, Blade Storm, Showstopper, Dismiss,
// High Gear...). Saved as localStorage "aim-auto-equip-v1" {strongest, skipMelee}; native-round.js sends localStorage
// with every round and aimval's host_settings.cpp reads it. Native rounds only. Same row look as native-video-setting.js.
(() => {
  if (window.__aimAutoEquipSetting) return;
  window.__aimAutoEquipSetting = true;
  const KEY = "aim-auto-equip-v1";
  const ROWS = [
    { id: "strongest", label: "Auto-equip prioritizes", hint: "After an ability puts your gun away, take out your strongest weapon or the one you held last", def: false, options: [[true, "Strongest"], [false, "Most recently equipped"]] },
    { id: "skipMelee", label: "Don't auto-equip melee", hint: "After an ability puts your gun away, never take out the knife", def: false, options: [[true, "On"], [false, "Off"]] },
  ];
  const read = () => { try { const v = JSON.parse(localStorage.getItem(KEY) ?? "{}"); return v && typeof v === "object" ? v : {}; } catch { return {}; } };
  const value = (id) => { const s = read(); return id in s ? s[id] : ROWS.find((r) => r.id === id).def; };
  const write = (id, v) => {
    const s = read(); s[id] = v;
    try { localStorage.setItem(KEY, JSON.stringify(s)); } catch {}
    sync();
  };

  function build(anchor) {
    const scope = [...anchor.attributes].filter((a) => a.name.startsWith("data-v-")).map((a) => a.name);
    let at = anchor;
    for (const r of ROWS) {
      const row = document.createElement("div");
      row.className = "hall-field hall-choice aim-auto-equip";
      row.dataset.setting = "autoEquip-" + r.id;
      row.innerHTML = '<span class="hall-field-text"><b></b><small></small></span><div class="hall-choice-options" role="radiogroup"></div>';
      row.querySelector("b").textContent = r.label;
      row.querySelector("small").textContent = r.hint + ". Native rounds only";
      row.lastElementChild.setAttribute("aria-label", r.label);
      for (const [v, label] of r.options) {
        const b = document.createElement("button");
        b.type = "button"; b.role = "radio"; b.textContent = label; b.dataset.value = JSON.stringify(v);
        b.onclick = () => write(r.id, v);
        row.lastElementChild.append(b);
      }
      for (const el of [row, ...row.querySelectorAll("*")]) for (const a of scope) el.setAttribute(a, "");
      at.after(row); at = row;
    }
  }

  function sync() {
    for (const anchor of document.querySelectorAll('.hall-field[data-setting="crouchToggle"]')) {
      if (!anchor.parentElement?.querySelector(":scope > .aim-auto-equip")) build(anchor);
    }
    for (const row of document.querySelectorAll(".hall-field.aim-auto-equip")) {
      const cur = JSON.stringify(value(row.dataset.setting.slice("autoEquip-".length)));
      for (const b of row.querySelectorAll("button")) {
        const on = b.dataset.value === cur;
        b.classList.toggle("is-active", on);
        b.setAttribute("aria-checked", String(on));
      }
    }
  }
  let queued = false;
  const later = () => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; sync(); }); };
  if (window.__aimWatchPage) window.__aimWatchPage(later, { childList: true, subtree: true });
  document.addEventListener("click", () => setTimeout(sync, 30), true);
  sync();
})();
