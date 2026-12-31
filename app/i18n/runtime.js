// Interface translation (Settings > Language, see language.js).
// The game shows English. When another language is chosen, main.js serves this file
// at /_aim_lang/<code>.js right after the pack (window.__aimLangPack = { code, strings }),
// and a small tag at the top of the lobby page loads it before the game starts.
// It swaps English text for the translation as it appears: text in the page, a few
// attributes (title, placeholder, aria-label, alt) and text drawn on canvases.
// Lines with no translation stay in English as a whole, so a sentence never ends up
// half translated.
(() => {
  if (window.__aimLang?.ready) return;
  const PACK = window.__aimLangPack || { code: "en", strings: {} };
  const CODE = PACK.code || "en";
  const META = PACK.meta || {
    code: CODE,
    htmlLang: CODE === "zh" ? "zh-CN" : CODE,
    dir: "ltr",
    cursive: false,
    uiOnly: false,
    canvasTranslate: true,
    listJoin: { ja: "、", zh: "、" }[CODE] ?? ", ",
    sentenceJoin: { ja: "", zh: "" }[CODE] ?? " ",
    stopMarks: { ja: { ".": "。" }, zh: { ".": "。" } }[CODE] || {},
  };
  const LIST_JOIN = META.listJoin ?? ({ ja: "、", zh: "、" }[CODE] ?? ", ");

  const norm = text => text.trim().replace(/\s+/g, " ");
  const drillTitle = text => norm(text).replace(/^(Easy|Hard)-(?=\S)/, "");
  const isStockDrill = (code, name) => typeof name === "string" && Object.hasOwn(PACK.stockDrills || {}, code)
    && drillTitle(PACK.stockDrills[code]) === drillTitle(name);
  const keep = (value, out) => value.match(/^\s*/)[0] + out + value.match(/\s*$/)[0];
  const LETTERS = /[A-Za-z]{2}/;
  const NUMBER = /[-+]?\d+(?:[.,:]\d+)*/g;
  const TRANSLATED_SCRIPT = /[぀-ヿ㐀-鿿가-힯\p{Script=Cyrillic}\p{Script=Arabic}\p{Script=Hebrew}\p{Script=Thaana}\p{Script=Syriac}]/u;

  // Exact lines, lines whose numbers change ("{}" stands for the changing part) and
  // ALL-CAPS versions of the same lines.
  const EXACT = new Map();
  const LOWER = new Map();
  const SHAPES = new Map(); // line with its numbers as "{}" -> translation with "{}"
  const PATTERNS = [];
  const escape = s => s.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
  const count = (s, re) => (s.match(re) || []).length;
  // A translation may use "{1}", "{2}", ... to put the changing parts in another order
  // ("{} of {} spots" -> "{2}곳 중 {1}곳"); a plain "{}" takes the next part in turn.
  const SLOT = /\{(\d?)\}/g;
  const fill = (value, parts) => {
    let i = 0;
    return value.replace(SLOT, (_, n) => parts[n ? Number(n) - 1 : i++] ?? "");
  };
  for (const [key, value] of Object.entries(PACK.strings || {})) {
    if (typeof value !== "string" || !value) continue;
    if (key.includes("{}")) {
      SHAPES.set(key, value);
      const parts = key.split("{}");
      // A pattern that starts with its changing part ("{} tasks") only takes numbers or known
      // words there, so it can't swallow an unrelated line ("Favorite tasks").
      PATTERNS.push([new RegExp("^" + parts.map(escape).join("(.+?)") + "$"), value, !key.startsWith("{}")]);
    } else {
      EXACT.set(key, value);
      LOWER.set(key.toLowerCase(), value);
      // A known line with numbers also covers the same line with other numbers,
      // when the translation keeps the same numbers in the same order.
      const nums = key.match(NUMBER);
      if (nums && count(value, NUMBER) === nums.length && JSON.stringify(value.match(NUMBER)) === JSON.stringify(nums)) {
        const shape = key.replace(NUMBER, "{}");
        if (!SHAPES.has(shape)) SHAPES.set(shape, value.replace(NUMBER, "{}"));
      }
    }
  }
  PATTERNS.sort((a, b) => b[0].source.length - a[0].source.length);

  // Lines that are already in their own language (language names, the Language panel).
  const PROTECT = new Set(["English", "한국어", "日本語", "中文", "Русский", "Português", "العربية"]);
  const missing = (window.__aimMissing = new Set());
  const cache = new Map();
  const shown = new WeakMap(); // text node -> its original text and what we displayed

  function sourceText(element) {
    if (!element) return "";
    const original = node => {
      const last = shown.get(node);
      return last?.out === node.data ? last.value : node.data;
    };
    if (element.nodeType === 3) return original(element);
    if (element.childNodes.length === 1 && element.firstChild.nodeType === 3) return original(element.firstChild);
    const walker = document.createTreeWalker(element, NodeFilter.SHOW_TEXT);
    let text = "";
    for (let node; (node = walker.nextNode());) text += original(node);
    return text;
  }

  function lookup(text) {
    if (EXACT.has(text)) return EXACT.get(text);
    // Same line with other numbers ("Round 3 of 5" -> "Round {} of {}").
    const numbers = text.match(NUMBER);
    if (numbers) {
      const shape = text.replace(NUMBER, "{}");
      if (SHAPES.has(shape)) return fill(SHAPES.get(shape), numbers);
    }
    // Lists of numbered names ("Strafer 1, Holder 2" in the Studio): each name translated,
    // joined the way the language writes lists. Only when every item ends in its number.
    // Checked before the patterns, which would otherwise take "1, Holder 2" as one number.
    if (text.includes(", ")) {
      const items = text.split(", ");
      if (items.every(s => /\S \d+$/.test(s))) {
        const out = items.map(s => lookup(s));
        if (!out.includes(null)) return out.join(LIST_JOIN);
      }
    }
    for (const [re, value, loose] of PATTERNS) {
      const m = re.exec(text);
      if (!m) continue;
      // The changing parts are translated too when they are known words (map names, ...).
      const parts = m.slice(1).map(part => {
        const t = part.trim();
        if (!t || /^[-+]?[\d.,:%×/ ]+[KkM]?$/.test(t)) return part;
        return lookup(t) ?? (loose ? part : null);
      });
      if (parts.includes(null)) continue;
      return fill(value, parts);
    }
    if (text === text.toUpperCase() && LOWER.has(text.toLowerCase())) return LOWER.get(text.toLowerCase());
    return null;
  }

  // A line made of several sentences ("15 bots at random spots. Bots shoot back (Gold).") is
  // translated sentence by sentence, but only when every sentence is known.
  // Also splits after a translated sentence ("…撃ち返してきます。 HP refills on every kill."): some
  // scripts add an English sentence to card text that is already translated.
  const SENTENCE = /(?<=[.!?;؛؟])\s+(?=[A-Z0-9])|(?<=[。！？])\s*(?=[A-Z0-9])/;
  const JOIN = META.sentenceJoin ?? ({ ja: "", zh: "" }[CODE] ?? " ");
  function lookupLine(text) {
    const whole = lookup(text);
    if (whole !== null) return whole;
    const parts = text.split(SENTENCE);
    if (parts.length < 2) return lookupBare(text);
    const out = [];
    for (const part of parts) {
      // Already translated (the game sometimes adds a sentence to text shown earlier).
      // A part with CJK, Cyrillic, or Arabic/RTL text can already be translated even with a Latin word in it.
      if (!LETTERS.test(part) || TRANSLATED_SCRIPT.test(part)) { out.push(part); continue; }
      const t = lookup(part) ?? lookupBare(part);
      if (t === null) return null;
      out.push(t);
    }
    return out.join(JOIN);
  }
  // A sentence keeps its own "." or ";" when the line is split ("Enemy positions when you died. 7 more…"),
  // but the dictionary has most lines without it: look it up bare and put the mark back.
  const STOP_MARK = META.stopMarks ?? ({ ja: { ".": "。" }, zh: { ".": "。" } }[CODE] || {});
  function lookupBare(part) {
    const m = /^(.*[^.;!?\s])([.;!?])$/.exec(part);
    if (!m) return null;
    const t = lookup(m[1]);
    if (t === null) return null;
    return /[.;!?。！？；؛؟]$/.test(t) ? t : t + (STOP_MARK[m[2]] || m[2]);
  }

  function translate(value) {
    if (typeof value !== "string") return value;
    if (!LETTERS.test(value)) {
      const text = value.trim();
      if (CODE === "ru" && /^(?:[-+]?\d[\d.,×\s]*)?[sm](?:\s*·\s*[\d.,]+%)?$/.test(text)) {
        return keep(value, text.replace(/[sm]/, unit => unit === "s" ? "с" : "м"));
      }
      return value;
    }
    const text = norm(value);
    if (PROTECT.has(text)) return value;
    let out = cache.get(text);
    if (out === undefined) {
      out = lookupLine(text);
      if (out === null) {
        if (text.length < 300) missing.add(text);
        out = text;
      }
      if (cache.size > 8000) cache.clear();
      cache.set(text, out);
    }
    return out === text ? value : keep(value, out);
  }

  window.__aimLang = {
    ready: true,
    code: CODE,
    dir: META.dir === "rtl" ? "rtl" : "ltr",
    cursive: Boolean(META.cursive),
    isRtl: META.dir === "rtl",
    uiOnly: Boolean(META.uiOnly),
    t: translate,
    sourceText,
    isStockDrill,
    sceneTitleAttr: brief => CODE !== "en" && PACK.stockDrills && brief?.name && brief.source !== "plaza"
      && (brief.source !== "workshop" || !isStockDrill(brief.workshop?.shareCode, brief.name)) ? "" : null,
    protect: (...list) => { for (const s of list) if (s) PROTECT.add(norm(String(s))); },
  };
  const applyRootAttrs = () => {
    const root = document.documentElement;
    if (!root) return;
    const targetDir = META.dir === "rtl" ? "rtl" : "ltr";
    const targetCursive = META.cursive ? "true" : "false";
    if (META.htmlLang && root.lang !== META.htmlLang) root.lang = META.htmlLang;
    if (root.dir !== targetDir) root.dir = targetDir;
    if (root.dataset.aimDir !== targetDir) root.dataset.aimDir = targetDir;
    if (root.dataset.aimCursive !== targetCursive) root.dataset.aimCursive = targetCursive;
    if (CODE !== "en" && root.dataset.aimLang !== CODE) root.dataset.aimLang = CODE;
  };
  applyRootAttrs();
  if (CODE === "en") return;

  // ---- page text ----
  const SKIP_TAGS = new Set(["SCRIPT", "STYLE", "CODE", "PRE", "NOSCRIPT", "SVG"]);
  const BASE_SKIP_SELECTOR = "[data-aim-no-translate], .aim-lang-panel, [contenteditable=''], [contenteditable='true']";
  const IN_ROUND_HUD_SELECTOR = ".al-hud, .al-hud-top, .al-ammo, .al-center-crosshair, .al-ads-sight, .al-bot-order, .al-guide-trigger, .al-jett, .es-mhud, .es-shotgraph, .es-frame-meter";
  const SKIP_SELECTOR = META.uiOnly ? `${BASE_SKIP_SELECTOR}, ${IN_ROUND_HUD_SELECTOR}` : BASE_SKIP_SELECTOR;
  // These are fields supplied by authors, not interface strings. For the native cards,
  // compare with the catalog so renamed stock drills are also left as written.
  const AUTHOR_FIELDS = ".pw-card h4, .pw-card-mk, .pw-dr-title, .pw-desc, .pw-maker > b, .es-byline b, .es-wl-eyebrow, .es-wl-desc, .es-wl-coach-by b";
  const ATTRS = ["title", "placeholder", "aria-label", "alt"];

  const skipped = el => !el || SKIP_TAGS.has(el.tagName) || !!el.closest?.(SKIP_SELECTOR);
  function authored(el) {
    if (CODE === "en" || !PACK.stockDrills) return false;
    if (el.closest(AUTHOR_FIELDS)) return true;
    const field = el.closest(".al-wk-body h3, .al-wk-body p");
    const card = field?.closest(".al-wk-card[data-share-code]");
    if (!card) return false;
    const code = card.dataset.shareCode;
    if (field.tagName === "P") return !Object.hasOwn(PACK.stockDrills || {}, code);
    return !window.__aimLang.isStockDrill(code, sourceText(field));
  }

  function doText(node) {
    const value = node.data;
    // A textarea's placeholder is interface text; its contents belong to the player.
    const parent = node.parentElement;
    if (shown.get(node)?.out === value || parent?.tagName === "TEXTAREA" || skipped(parent) || authored(parent)) return;
    const out = translate(value);
    shown.set(node, { value, out });
    if (out !== value) node.data = out;
  }

  const shownAttr = new WeakMap(); // element -> { attribute: text we put there }
  function doAttr(el, name) {
    const value = el.getAttribute(name);
    if (value == null || skipped(el) || authored(el)) return;
    const seen = shownAttr.get(el) || {};
    if (seen[name] === value) return;
    const out = translate(value);
    seen[name] = out;
    shownAttr.set(el, seen);
    if (out !== value) el.setAttribute(name, out);
  }
  // Buttons drawn as <input type="button" value="...">.
  function doInput(el) {
    if (/^(button|submit|reset)$/i.test(el.type || "")) {
      const out = translate(el.value);
      if (out !== el.value) el.value = out;
    }
  }

  function doTree(root) {
    if (root.nodeType === 3) return doText(root);
    if (root.nodeType !== 1 && root.nodeType !== 9 && root.nodeType !== 11) return;
    if (root.nodeType === 1 && skipped(root)) return;
    const walker = document.createTreeWalker(root, NodeFilter.SHOW_ELEMENT | NodeFilter.SHOW_TEXT, {
      acceptNode: n => (n.nodeType === 1 && skipped(n) ? NodeFilter.FILTER_REJECT : NodeFilter.FILTER_ACCEPT),
    });
    for (let n = walker.currentNode; n; n = walker.nextNode()) {
      if (n.nodeType === 3) doText(n);
      else if (n.nodeType === 1) {
        for (const a of ATTRS) if (n.hasAttribute(a)) doAttr(n, a);
        if (n.tagName === "INPUT") doInput(n);
      }
    }
  }

  const observer = new MutationObserver(records => {
    for (const r of records) {
      if (r.type === "characterData") doText(r.target);
      else if (r.type === "attributes") doAttr(r.target, r.attributeName);
      else for (const n of r.addedNodes) doTree(n);
    }
  });
  observer.observe(document.documentElement, {
    childList: true, subtree: true, characterData: true, attributes: true, attributeFilter: ATTRS,
  });
  // ---- text put on the page by stylesheets (content: "Categories" and the like) ----
  // Such text is not in the page, so each rule that sets an English content line gets a
  // copy of itself with the translation, in one stylesheet of our own kept up to date.
  let cssSheet = null;
  let cssTimer = 0;
  const cssDone = new Set(); // "selector\u0000text" already overridden
  // The copy keeps the @media / @supports it sits in: outside them, a ::before with content would
  // appear where the original rule never applies.
  function scanRules(rules, out, wrap = []) {
    for (const rule of rules) {
      if (rule.cssRules && rule.cssRules.length && !rule.selectorText) {
        const condition = window.CSSMediaRule && rule instanceof CSSMediaRule ? `@media ${rule.media.mediaText}`
          : window.CSSSupportsRule && rule instanceof CSSSupportsRule ? `@supports ${rule.conditionText}`
          : window.CSSContainerRule && rule instanceof CSSContainerRule ? `@container ${rule.conditionText}` : null;
        scanRules(rule.cssRules, out, condition ? [...wrap, condition] : wrap);
        continue;
      }
      const content = rule.style?.content;
      if (!content || content[0] !== '"' || !rule.selectorText) continue;
      let text;
      try { text = JSON.parse(content); } catch { continue; }
      const key = wrap.join("\u0000") + "\u0000" + rule.selectorText + "\u0000" + text;
      if (cssDone.has(key) || !LETTERS.test(text)) continue;
      cssDone.add(key);
      const translated = translate(text);
      if (translated === text) continue;
      out.push(wrap.reduceRight((inner, condition) => `${condition}{${inner}}`, `${rule.selectorText}{content:${JSON.stringify(translated)} !important}`));
    }
  }
  // The game window adds its stylesheets with insertCSS, which document.styleSheets does not list:
  // main.js puts their text lines in the pack (PACK.css, i18n/css-content.cjs).
  let packCssDone = false;
  function doStyles() {
    cssTimer = 0;
    const outRules = [];
    if (!packCssDone && PACK.css) {
      packCssDone = true;
      try { const sheet = new CSSStyleSheet(); sheet.replaceSync(PACK.css); scanRules(sheet.cssRules, outRules); }
      catch (error) { console.warn("Language: stylesheet lines", error); }
    }
    for (const sheet of document.styleSheets) {
      if (sheet.ownerNode === cssSheet) continue;
      let rules;
      try { rules = sheet.cssRules; } catch { continue; } // another origin's stylesheet
      if (rules) scanRules(rules, outRules);
    }
    if (!outRules.length) return;
    if (!cssSheet || !cssSheet.isConnected) {
      cssSheet = document.createElement("style");
      cssSheet.dataset.aimLangCss = "";
      (document.head || document.documentElement).appendChild(cssSheet);
    }
    cssSheet.appendChild(document.createTextNode(outRules.join("\n") + "\n"));
  }
  const queueStyles = () => { if (!cssTimer) cssTimer = setTimeout(doStyles, 50); };
  new MutationObserver(records => {
    for (const r of records) for (const n of r.addedNodes) {
      if (n.nodeName === "STYLE" || n.nodeName === "LINK") {
        if (n !== cssSheet) { queueStyles(); if (n.nodeName === "LINK") n.addEventListener("load", queueStyles, { once: true }); }
      }
    }
  }).observe(document.documentElement, { childList: true, subtree: true });

  const start = () => { doTree(document.documentElement); queueStyles(); };
  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", start, { once: true });
  window.addEventListener("load", queueStyles, { once: true });
  start();

  // ---- text drawn on canvases (HUD, shooting-error.js, result charts) ----
  const TRANSLATE_CANVAS = META.canvasTranslate !== false;
  const PIN_CANVAS_LTR = META.dir === "rtl" && !TRANSLATE_CANVAS;
  for (const Ctx of [window.CanvasRenderingContext2D, window.OffscreenCanvasRenderingContext2D]) {
    if (!Ctx) continue;
    for (const name of ["fillText", "strokeText", "measureText"]) {
      const original = Ctx.prototype[name];
      if (typeof original !== "function") continue;
      Ctx.prototype[name] = function (text, ...rest) {
        if (PIN_CANVAS_LTR) {
          // Keep canvases strictly untranslated and pinned to LTR so physical (x, y) anchors and minus signs never flip.
          const prevDir = this.direction;
          if (prevDir !== "ltr") this.direction = "ltr";
          try {
            return original.call(this, text, ...rest);
          } finally {
            if (this.direction !== prevDir) this.direction = prevDir;
          }
        }
        return original.call(this, typeof text === "string" ? translate(text) : text, ...rest);
      };
    }
  }
})();
