// Obsidian theme chrome (unified framed bar v4):
// Styles .hall-topnav as the exact 38px inset rmpc bar, injects clean .obs-maintab
// buttons on the left, hides only .hall-brand & .hall-tabs, and leaves .es-bar,
// .hall-topnav-right, and .es-exit-btn natively mounted on the right.
(() => {
  if (window.__obsChrome) return;
  window.__obsChrome = true;

  if (!document.getElementById("obs-lav-logo-svg")) {
    const holder = document.createElement("div");
    holder.id = "obs-lav-logo-svg";
    holder.style.cssText = "position:absolute;width:0;height:0;overflow:hidden;pointer-events:none";
    holder.innerHTML = '<svg width="0" height="0" aria-hidden="true"><filter id="obs-lav-logo" color-interpolation-filters="sRGB"><feColorMatrix type="matrix" values="0.70 0.30 0 0 0  0.58 0.42 0 0 0  1 0 0 0 0  0 0 0 1 0"/></filter></svg>';
    (document.body || document.documentElement).appendChild(holder);
  }

  const SECTIONS = [
    { name: "training",   keys: ["train", "play", "lobby"] },
    { name: "workshop",   keys: ["target workshop", "workshop"] },
    { name: "community",  keys: ["community"] },
    { name: "history",    keys: ["history", "runs"] },
    { name: "collection", keys: ["collection", "skins", "arsenal"] },
    { name: "settings",   keys: ["setting"] },
  ];

  let tabsWrap = null;

  function findRealTab(nav, idx) {
    const real = Array.from(nav.querySelectorAll(".hall-tabs .hall-tab"));
    const sec = SECTIONS[idx];
    if (sec) {
      for (const k of sec.keys) {
        const hit = real.find((el) => {
          const t = (el.textContent || "").trim().toLowerCase();
          if (sec.name === "workshop" && t.includes("community")) return false;
          return t.includes(k);
        });
        if (hit) return hit;
      }
    }
    return real[idx] || null;
  }

  function makeTabsWrap() {
    const wrap = document.createElement("div");
    wrap.className = "obs-nav-tabs";
    wrap.setAttribute("role", "tablist");
    wrap.setAttribute("aria-label", "Main sections");

    SECTIONS.forEach((sec, i) => {
      const b = document.createElement("button");
      b.type = "button";
      b.className = "obs-maintab" + (i === 0 ? " is-on" : "");
      b.textContent = sec.name;
      b.addEventListener("click", () => {
        const nav = document.querySelector(".hall-topnav");
        if (!nav) return;
        const target = findRealTab(nav, i);
        if (target) target.click();
        setTimeout(sync, 40);
      });
      wrap.appendChild(b);
    });
    return wrap;
  }

  function sync() {
    document.body.classList.remove("obs-top-ready", "obs-top-open", "obs-top-pinned");
    document.querySelectorAll(".obs-top-zone, .obs-pin-btn, .obs-unified-bar").forEach((el) => el.remove());

    const nav = document.querySelector(".hall-topnav");
    const inRound = document.body.classList.contains("al-training-active");
    const on = !!nav && !inRound;
    const isLobby = !!document.querySelector(".es-ml");
    const isTw = !!document.querySelector(".tw-root") && !isLobby;

    document.documentElement.classList.toggle("obs-bar4-on", on);
    document.documentElement.classList.toggle("obs-bar4-lobby", on && isLobby);
    document.documentElement.classList.toggle("obs-tw-on", on && isTw);
    if (!nav) return;

    nav.classList.add("obs-bar-host");
    // === OBS-HIDE-SUN-V7 START ===
    const rightBox = nav.querySelector(".hall-topnav-right");
    if (rightBox) {
      for (const btn of rightBox.querySelectorAll("button, a, [role='button']")) {
        if (btn.classList.contains("hall-sens") || btn.closest(".hall-sens")) continue;
        if (btn.classList.contains("obs-hide-sun")) continue;
        const meta = [
          btn.className || "",
          btn.title || "",
          btn.getAttribute("aria-label") || "",
          btn.getAttribute("data-testid") || "",
        ].join(" ");
        const hasSunWord = /\b(theme|light|dark|sun|moon|bright|brightness|night|appearance|palette)\b/i.test(meta);
        let hasSunShape = false;
        const svg = btn.querySelector("svg");
        if (svg && !(btn.textContent || "").trim()) {
          const hasCircle = !!svg.querySelector("circle, ellipse");
          const rayCount = svg.querySelectorAll("line, polyline").length;
          const pathEls = Array.from(svg.querySelectorAll("path"));
          const mMoves = pathEls.reduce((n, el) => n + ((el.getAttribute("d") || "").match(/[Mm]/g) || []).length, 0);
          hasSunShape = (hasCircle && (rayCount >= 6 || pathEls.length >= 6 || mMoves >= 6)) || mMoves >= 9;
        }
        if (hasSunWord || hasSunShape) {
          btn.classList.add("obs-hide-sun");
          if (
            btn.parentElement &&
            btn.parentElement !== rightBox &&
            btn.parentElement.children.length === 1 &&
            !btn.parentElement.classList.contains("hall-sens")
          ) {
            btn.parentElement.classList.add("obs-hide-sun");
          }
        }
      }
    }
    // === OBS-HIDE-SUN-V7 END ===

    // Hide only native brand & native tab list (or a left-wrapper containing only them)
    for (const child of Array.from(nav.children)) {
      if (child.classList.contains("obs-nav-tabs")) continue;
      if (child.matches(".hall-brand, .hall-tabs")) {
        child.classList.add("obs-hidden-native");
      } else if (
        child.querySelector(".hall-brand, .hall-tabs") &&
        !child.querySelector(".es-bar, .hall-topnav-right, .es-exit-btn, .hall-sens")
      ) {
        child.classList.add("obs-hidden-native");
      } else {
        child.classList.remove("obs-hidden-native");
      }
    }

    // Mount our clean img-2 tab strip as the first child of .hall-topnav
    if (!tabsWrap) tabsWrap = makeTabsWrap();
    if (nav.firstElementChild !== tabsWrap) {
      nav.insertBefore(tabsWrap, nav.firstChild);
    }

    // Highlight active section tab from the real .hall-tabs state
    let activeIdx = -1;
    for (let i = 0; i < SECTIONS.length; i++) {
      const r = findRealTab(nav, i);
      if (r && (r.classList.contains("is-active") || r.classList.contains("active") || r.getAttribute("aria-current") === "page")) {
        activeIdx = i;
        break;
      }
    }
    if (activeIdx < 0) activeIdx = isLobby ? 0 : (isTw ? 1 : -1);

    tabsWrap.querySelectorAll(".obs-maintab").forEach((b, i) => {
      const active = i === activeIdx;
      b.classList.toggle("is-on", active);
      if (active) b.setAttribute("aria-current", "page");
      else b.removeAttribute("aria-current");
      const r = findRealTab(nav, i);
      const tip = ((r && r.textContent.trim()) || SECTIONS[i].name) + " / open this page";
      if (b.title !== tip) b.title = tip;
    });
  }

  let raf = 0;
  const schedule = () => {
    if (raf) return;
    raf = requestAnimationFrame(() => { raf = 0; sync(); });
  };
  try {
    new MutationObserver(schedule).observe(document.body, {
      childList: true, subtree: true, attributes: true, attributeFilter: ["class", "aria-current"]
    });
  } catch {}
  sync();
  setInterval(sync, 600);
})();

// === OBS-DEATH-TELEMETRY-V14 START ===
(() => {
  if (window.__obsDeathV14) return;
  window.__obsDeathV14 = true;

  const MARK_RE = /\b(pre-aim score|first-sight placement|head-level placement|round replay|position map|shots dodged|vs last run|overflick|back to valorant training)\b/i;

  const norm = (s) => String(s || "").replace(/\s+/g, " ").trim();
  const stamp = (el, k, v) => { if (el && el.getAttribute(k) !== v) el.setAttribute(k, v); };

  function tagDeathScreen() {
    const bodyText = document.body ? (document.body.innerText || "") : "";
    if (!bodyText || bodyText.length < 40) {
      document.documentElement.classList.remove("obs-ds-on");
      return;
    }

    const found = new Set();
    const low = bodyText.toLowerCase();
    for (const k of ["pre-aim score", "position map", "round replay", "shots dodged", "first-sight placement", "head-level placement", "vs last run", "back to valorant training"]) {
      if (low.includes(k)) found.add(k);
    }

    if (found.size < 3) {
      document.documentElement.classList.remove("obs-ds-on");
      document.querySelectorAll("[data-obs-ds-root]").forEach((n) => n.removeAttribute("data-obs-ds-root"));
      return;
    }

    // Locate smallest container wrapping both Pre-Aim Score / Position Map / Play Again
    const walker = document.createTreeWalker(document.body, NodeFilter.SHOW_ELEMENT);
    let anchorPre = null, anchorMap = null, anchorBack = null, cur;
    while ((cur = walker.nextNode())) {
      if (cur.children.length > 0 && cur.children.length > 2) continue;
      const t = norm(cur.textContent).toLowerCase();
      if (!t || t.length > 42) continue;
      if (!anchorPre && t === "pre-aim score") anchorPre = cur;
      else if (!anchorMap && t === "position map") anchorMap = cur;
      else if (!anchorBack && /^back to /.test(t) && (cur.tagName === "BUTTON" || cur.tagName === "A")) anchorBack = cur;
      if (anchorPre && anchorMap && anchorBack) break;
    }

    let root = null;
    if (anchorMap && (anchorPre || anchorBack)) {
      const other = anchorPre || anchorBack;
      let p = anchorMap;
      while (p && p !== document.documentElement) {
        if (p.contains(other) && (!anchorBack || p.contains(anchorBack))) { root = p; break; }
        p = p.parentElement;
      }
      // Step up 1 level if direct LCA doesn't include top header ("ELIMINATED")
      if (root && root.parentElement && root.parentElement !== document.body && !/eliminated/i.test(root.innerText || "") && /eliminated/i.test(root.parentElement.innerText || "")) {
        root = root.parentElement;
      }
    }
    if (!root) root = document.body;

    document.querySelectorAll("[data-obs-ds-root]").forEach((n) => { if (n !== root) n.removeAttribute("data-obs-ds-root"); });
    stamp(root, "data-obs-ds-root", "1");
    document.documentElement.classList.add("obs-ds-on");

    // 1. Tag buttons
    root.querySelectorAll("button, a").forEach((b) => {
      const t = norm(b.textContent);
      if (/^play again$/i.test(t)) stamp(b, "data-obs-ds", "play-again");
      else if (/^back to /i.test(t)) stamp(b, "data-obs-ds", "back-btn");
      else if (/^how it works$/i.test(t)) stamp(b, "data-obs-ds", "how-btn");
      else if (/^\d+(?:\.\d+)?x$/i.test(t)) stamp(b, "data-obs-ds", "speed-btn");
    });

    // 2. Tag key badges, headers, deltas, and overlapping "Your killer" pill
    const els = root.querySelectorAll("h1, h2, h3, h4, span, div, p, b, strong, em");
    for (const el of els) {
      if (el.children.length > 3) continue;
      const t = norm(el.textContent);
      if (!t || t.length > 64) continue;
      const cs = getComputedStyle(el);

      if (/^eliminated$/i.test(t) && el.children.length === 0) {
        stamp(el, "data-obs-ds", "elim-text");
        if (el.parentElement && norm(el.parentElement.textContent).length <= 60) {
          const pr = el.parentElement;
          const pbg = getComputedStyle(pr).backgroundColor;
          if (pbg && pbg !== "rgba(0, 0, 0, 0)" && pbg !== "transparent") stamp(pr, "data-obs-ds", "elim-badge");
          else stamp(el, "data-obs-ds", "elim-badge");
        }
      } else if (/valorant training\s*[·•\-]\s*complete/i.test(t) && el.children.length === 0) {
        stamp(el, "data-obs-ds", "complete-pill");
      } else if (/^[●•]?\s*round replay$/i.test(t) && el.children.length <= 1) {
        stamp(el, "data-obs-ds", "replay-pill");
      } else if (/^needs work$/i.test(t) && el.children.length === 0) {
        stamp(el, "data-obs-ds", "grade-pill");
      } else if (/^(pre-aim score|position map)$/i.test(t) && el.children.length === 0) {
        stamp(el, "data-obs-ds", "sec-head");
      } else if (/^your killer$/i.test(t) && el.children.length === 0) {
        if (cs.position === "absolute") {
          stamp(el, "data-obs-ds", "killer-float");
          if (el.parentElement && el.parentElement !== root) stamp(el.parentElement, "data-obs-ds", "killer-chip");
        } else {
          stamp(el, "data-obs-ds", "killer-inline");
        }
      } else if (/^-\s?\d[\d,.]*%?$/.test(t) && el.children.length === 0 && t.length <= 10) {
        if (parseFloat(cs.fontSize) <= 13.5) stamp(el, "data-obs-ds", "delta-neg");
      } else if (/^\+\s?\d[\d,.]*%?$/.test(t) && el.children.length === 0 && t.length <= 10) {
        if (parseFloat(cs.fontSize) <= 13.5) stamp(el, "data-obs-ds", "delta-pos");
      } else if (/^(easy|medium|hard|pro|custom)[- ]/i.test(t) && parseFloat(cs.fontSize) >= 20) {
        stamp(el, "data-obs-ds", "hero-title");
      } else if (/^\d{1,2}\s*left$/i.test(t) && parseFloat(cs.fontSize) >= 16) {
        stamp(el, "data-obs-ds", "left-count");
      } else if (/^\d+\s*pts$/i.test(t) && el.children.length <= 1) {
        stamp(el, "data-obs-ds", "pts-unit");
      }

      // Soften any thin screaming orange/magenta progress fills inside root
      if (el.children.length === 0 && !el.hasAttribute("data-obs-ds")) {
        const r = el.getBoundingClientRect();
        if (r.height >= 2 && r.height <= 12 && r.width >= 8 && r.width <= 420) {
          const bg = cs.backgroundColor || "";
          const m = bg.match(/rgba?\((\d+),\s*(\d+),\s*(\d+)/);
          if (m) {
            const [R, G, B] = [+m[1], +m[2], +m[3]];
            const isWarm = (R >= 210 && G <= 185 && B <= 120) || (R >= 200 && G <= 95 && B >= 130);
            if (isWarm) stamp(el, "data-obs-ds", "accent-bar");
          }
        }
      }
    }

    // 3. Tag the Position Map wrapper so the tactical blueprint grid frames it cleanly
    let mapEl = null, maxArea = 0;
    root.querySelectorAll("canvas, svg").forEach((m) => {
      const r = m.getBoundingClientRect();
      if (r.width >= 180 && r.height >= 180 && r.width * r.height > maxArea) {
        maxArea = r.width * r.height;
        mapEl = m;
      }
    });
    if (mapEl) {
      const mr = mapEl.getBoundingClientRect();
      let wrap = mapEl.parentElement;
      let best = wrap;
      while (wrap && wrap !== root && wrap !== document.body) {
        const wr = wrap.getBoundingClientRect();
        if (wr.height > mr.height + 70 || wr.width > mr.width + 260) break;
        if (/round replay|left standing|back to /i.test(wrap.innerText || "")) break;
        best = wrap;
        wrap = wrap.parentElement;
      }
      if (best) stamp(best, "data-obs-ds", "map-stage");
    }

    // 4. Tag mini sparkline chart SVG/canvas in the left column
    root.querySelectorAll("canvas, svg").forEach((m) => {
      if (m === mapEl) return;
      const r = m.getBoundingClientRect();
      if (r.width >= 120 && r.height >= 45 && r.height <= 160 && m.parentElement) {
        stamp(m.parentElement, "data-obs-ds", "chart-well");
      }
    });

    // 5. Tag top header bar divider stripes if any
    root.querySelectorAll("header, div").forEach((d) => {
      const bg = getComputedStyle(d).backgroundImage || "";
      if (bg.includes("repeating-linear-gradient") && d.getBoundingClientRect().height <= 16) {
        stamp(d, "data-obs-ds", "stripe-div");
      }
    });

    // 6. Soften enemy distance rows ("9 m", "22 m")
    root.querySelectorAll("div, li, tr").forEach((row) => {
      if (row.children.length < 2 || row.children.length > 5) return;
      const t = norm(row.textContent);
      if (/\b\d{1,3}\s*m$/.test(t) && t.length <= 42 && !/saw it from/i.test(t) && row.getBoundingClientRect().height <= 42) {
        stamp(row, "data-obs-ds", "enemy-row");
      }
    });
  }

  let timer = 0;
  const run = () => { clearTimeout(timer); timer = setTimeout(tagDeathScreen, 70); };
  try {
    new MutationObserver(run).observe(document.body, { childList: true, subtree: true });
  } catch {}
  setInterval(tagDeathScreen, 900);
  tagDeathScreen();
})();
// === OBS-DEATH-TELEMETRY-V14 END ===
