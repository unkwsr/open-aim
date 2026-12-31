// varied-bots-v1: Settings > Controls row "Fight bots". Varied (default): every bot that fights (Aim Rush layouts,
// Boxyard, the Iso 1v1, Creator Hunters) draws its own habits at each spawn, and Iso's shield is hit where it is drawn.
// Classic: the original bots. Saved as localStorage "aim-varied-bots-v1" ("varied" | "classic"); native-round.js puts
// it in the scene as rules.variedBots, so a recorded run plays back with the bots it was played with. Varied rounds
// are never sent to the online leaderboards (main.js submitScore). Same row look as auto-equip-setting.js.
(() => {
  if (window.__aimVariedBotsSetting) return;
  window.__aimVariedBotsSetting = true;
  const KEY = "aim-varied-bots-v1";
  const OPTIONS = [["varied", "Varied"], ["classic", "Classic"]];
  const read = () => { try { return localStorage.getItem(KEY) === "classic" ? "classic" : "varied"; } catch { return "varied"; } };

  function build(anchor) {
    const scope = [...anchor.attributes].filter((a) => a.name.startsWith("data-v-")).map((a) => a.name);
    const row = document.createElement("div");
    row.className = "hall-field hall-choice aim-varied-bots";
    row.dataset.setting = "variedBots";
    row.innerHTML = '<span class="hall-field-text"><b></b><small></small></span><div class="hall-choice-options" role="radiogroup"></div>';
    row.querySelector("b").textContent = "Fight bots";
    row.querySelector("small").textContent = "Varied: each bot has its own strafe, crouch and spray habits, and its rounds stay off the online leaderboards. Classic: the original bots. Applies to the next drill you open. Native rounds only";
    row.lastElementChild.setAttribute("aria-label", "Fight bots");
    for (const [value, label] of OPTIONS) {
      const b = document.createElement("button");
      b.type = "button"; b.role = "radio"; b.textContent = label; b.dataset.value = value;
      b.onclick = () => { try { localStorage.setItem(KEY, value); } catch {} sync(); };
      row.lastElementChild.append(b);
    }
    for (const el of [row, ...row.querySelectorAll("*")]) for (const a of scope) el.setAttribute(a, "");
    anchor.after(row);
  }

  function sync() {
    for (const anchor of document.querySelectorAll('.hall-field[data-setting="crouchToggle"]')) {
      if (!anchor.parentElement?.querySelector(":scope > .aim-varied-bots")) build(anchor);
    }
    const current = read();
    for (const b of document.querySelectorAll(".hall-field.aim-varied-bots button")) {
      const on = b.dataset.value === current;
      b.classList.toggle("is-active", on);
      b.setAttribute("aria-checked", String(on));
    }
  }
  let queued = false;
  const later = () => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; sync(); }); };
  if (window.__aimWatchPage) window.__aimWatchPage(later, { childList: true, subtree: true });
  document.addEventListener("click", () => setTimeout(sync, 30), true);
  sync();
})();
