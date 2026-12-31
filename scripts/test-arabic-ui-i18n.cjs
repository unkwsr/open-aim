const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const ROOT = path.resolve(__dirname, "..");
const APP_DIR = path.join(ROOT, "app");

const { getLocaleMeta } = require(path.join(APP_DIR, "i18n", "locale-meta.cjs"));
const { cssContentRules } = require(path.join(APP_DIR, "i18n", "css-content.cjs"));

function splitTopLevelCommas(prelude) {
  const out = [];
  let depth = 0;
  let start = 0;
  for (let i = 0; i < prelude.length; i++) {
    const ch = prelude[i];
    if (ch === "(") depth++;
    else if (ch === ")") depth = Math.max(0, depth - 1);
    else if (ch === "," && depth === 0) {
      out.push(prelude.slice(start, i).trim());
      start = i + 1;
    }
  }
  out.push(prelude.slice(start).trim());
  return out.filter(Boolean);
}

test("locale-meta configures Arabic as selective UI-only cursive RTL and keeps shipped locales LTR", () => {
  for (const code of ["en", "ko", "ja", "zh", "ru", "pt-BR"]) {
    const m = getLocaleMeta(code);
    assert.equal(m.dir, "ltr", code);
    assert.equal(m.cursive, false, code);
    assert.equal(m.uiOnly, false, code);
    assert.equal(m.canvasTranslate, true, code);
  }

  const ar = getLocaleMeta("ar");
  assert.equal(ar.dir, "rtl");
  assert.equal(ar.cursive, true);
  assert.equal(ar.uiOnly, true);
  assert.equal(ar.canvasTranslate, false);
  assert.equal(ar.listJoin, "، ");
  assert.equal(ar.stopMarks["?"], "؟");
  assert.equal(ar.stopMarks[";"], "؛");
});

test("ar.json has valid UTF-8 encoding, placeholder integrity, preserved VALORANT proper nouns/ranks, and unified glossary", () => {
  const arPath = path.join(APP_DIR, "i18n", "ar.json");
  const raw = fs.readFileSync(arPath);
  assert.ok(!(raw[0] === 0xef && raw[1] === 0xbb && raw[2] === 0xbf), "ar.json must not have a UTF-8 BOM");
  const ar = JSON.parse(raw.toString("utf8"));
  const entries = Object.entries(ar);
  assert.ok(entries.length >= 4100, `expected >= 4100 Arabic UI entries, got ${entries.length}`);

  const forbiddenScripts = /[\u0400-\u04FF\u3040-\u30FF\u4E00-\u9FFF\uAC00-\uD7AF]/;
  const protectedProperNouns = [
    "VALORANT", "openVaim", "Discord", "Ko-fi",
    "Vandal", "Phantom", "Sheriff", "Operator", "Marshal", "Outlaw", "Guardian", "Bulldog", "Spectre", "Stinger", "Ares", "Odin", "Ghost",
    "Ascent", "Bind", "Breeze", "Fracture", "Haven", "Icebox", "Lotus", "Pearl", "Split", "Sunset", "Abyss", "Corrode", "Summit",
    "Jett", "Neon", "Raze", "Reyna", "Iso", "Chamber", "KAY/O", "Phoenix",
    "Bronze", "Silver", "Gold", "Platinum", "Diamond", "Ascendant", "Immortal", "Radiant",
    "FPS", "eDPI", "DPI", "FOV", "VSync", "ADS",
  ];
  const escapeRe = (s) => s.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
  const properNounExceptions = new Map([
    ["Classic Blue", new Set(["Classic"])],
    ["Classic look with wood furniture and a curved magazine. Cosmetic only; spread and recoil unchanged", new Set(["Classic"])],
    ["Bind Scope 2x zoom in Controls first. Until then a second click still goes to 2x.", new Set(["Bind"])],
    ["Bind keys, all five mouse buttons and the scroll wheel", new Set(["Bind"])],
    ["Movement, combat, abilities and training shortcuts. Bind keys, all five mouse buttons and the scroll wheel", new Set(["Bind"])],
    ["Fade duration", new Set(["Fade"])],
  ]);
  const matchers = protectedProperNouns.map((tok) => ({
    tok,
    re: new RegExp(`(?<![A-Za-z0-9-])${escapeRe(tok)}(?![A-Za-z0-9-])`),
  }));

  for (const [key, val] of entries) {
    assert.equal(typeof val, "string");
    assert.ok(val.trim().length > 0, `empty value for ${key}`);
    assert.ok(!forbiddenScripts.test(val), `non-Arabic/non-Latin script leak in ${key}`);

    const keySlots = (key.match(/\{\}/g) || []).length;
    const plainSlots = (val.match(/\{\}/g) || []).length;
    const numSlots = [...val.matchAll(/\{(\d+)\}/g)].map((m) => Number(m[1]));
    if (keySlots === 0) {
      assert.equal(plainSlots + numSlots.length, 0, `unexpected placeholder in ${key}`);
    } else if (numSlots.length > 0) {
      assert.equal(plainSlots, 0, `mixed plain and numbered slots in ${key}`);
      const uniq = [...new Set(numSlots)].sort((a, b) => a - b);
      assert.deepEqual(uniq, Array.from({ length: keySlots }, (_, i) => i + 1), `invalid numbered slots in ${key}`);
    } else {
      assert.equal(plainSlots, keySlots, `placeholder count mismatch in ${key}`);
    }

    const skipTokens = properNounExceptions.get(key);
    for (const { tok, re } of matchers) {
      if (skipTokens?.has(tok)) continue;
      if (re.test(key)) {
        assert.ok(val.includes(tok), `expected "${tok}" preserved in English for key: ${key} -> ${val}`);
      }
    }
  }

  // Canonical glossary terms
  assert.equal(ar["VALORANT Training"], "تدريبات VALORANT");
  assert.equal(ar["Target Workshop"], "ورشة الأهداف");
  assert.equal(ar["Community Workshop"], "ورشة المجتمع");
  assert.equal(ar["Settings"], "الإعدادات");
  assert.equal(ar["Language"], "اللغة");
  assert.equal(ar["Playlists"], "قوائم التمارين");
  assert.equal(ar["Training History"], "سجل التدريب");
  assert.equal(ar["Training history"], "سجل التدريب");
  assert.equal(ar["Accuracy"], "الدقة");
  assert.equal(ar["Hit rate"], "معدل الإصابة");
  assert.equal(ar["Personal best"], "أفضل رقم شخصي");
  assert.equal(ar["Crosshair"], "مؤشر التصويب");
  assert.equal(ar["Sensitivity"], "الحساسية");
});

test("runtime translates UI/Analytics strings for Arabic while keeping Canvas 2D and In-Round HUD strictly untranslated and LTR", () => {
  const runtimeSrc = fs.readFileSync(path.join(APP_DIR, "i18n", "runtime.js"), "utf8");
  const ar = JSON.parse(fs.readFileSync(path.join(APP_DIR, "i18n", "ar.json"), "utf8"));
  const canvasCalls = [];

  function MockCanvas2D() {
    this.direction = "inherit";
  }
  MockCanvas2D.prototype.fillText = function (text) {
    canvasCalls.push({ text, direction: this.direction });
  };
  MockCanvas2D.prototype.strokeText = function (text) {
    canvasCalls.push({ text, direction: this.direction });
  };
  MockCanvas2D.prototype.measureText = function (text) {
    canvasCalls.push({ text, direction: this.direction });
    return { width: 40 };
  };

  // Simulate two DOM text nodes: one inside Lobby/Settings, one inside In-Round HUD (.al-hud)
  const lobbyParent = { tagName: "BUTTON", closest: () => null };
  const hudParent = { tagName: "DIV", closest: (sel) => (sel.includes(".al-hud") ? {} : null) };
  const lobbyNode = { nodeType: 3, data: "Settings", parentElement: lobbyParent };
  const hudNode = { nodeType: 3, data: "Accuracy", parentElement: hudParent };

  const nodes = [lobbyNode, hudNode];
  const docEl = {
    lang: "en",
    dir: "ltr",
    dataset: {},
    nodeType: 1,
    tagName: "HTML",
    closest: () => null,
    hasAttribute: () => false,
  };

  const sandbox = {
    __aimLangPack: { code: "ar", meta: getLocaleMeta("ar"), strings: ar, stockDrills: { "a17a0060000001c0": "Stock" } },
    CanvasRenderingContext2D: MockCanvas2D,
    OffscreenCanvasRenderingContext2D: MockCanvas2D,
    MutationObserver: class { observe() {} },
    NodeFilter: { SHOW_TEXT: 4, SHOW_ELEMENT: 1, FILTER_ACCEPT: 1, FILTER_REJECT: 2 },
    addEventListener() {},
    setTimeout: () => 0,
    clearTimeout() {},
    console,
    document: {
      readyState: "complete",
      documentElement: docEl,
      head: docEl,
      styleSheets: [],
      createTreeWalker: () => {
        let i = -1;
        return {
          currentNode: docEl,
          nextNode: () => (++i < nodes.length ? nodes[i] : null),
        };
      },
      createElement: () => ({ dataset: {}, appendChild() {} }),
      createTextNode: (s) => s,
      addEventListener() {},
    },
  };
  sandbox.window = sandbox;
  vm.runInNewContext(runtimeSrc, sandbox);

  assert.equal(docEl.dir, "rtl");
  assert.equal(docEl.dataset.aimCursive, "true");
  assert.equal(lobbyNode.data, "الإعدادات", "Lobby/Settings DOM text must translate to Arabic");
  assert.equal(hudNode.data, "Accuracy", "In-round HUD DOM text must stay untouched in English");

  const ctx = new MockCanvas2D();
  ctx.fillText("Shooting Error", 0, 10);
  assert.equal(canvasCalls[0].text, "Shooting Error", "Canvas 2D labels must stay untouched in English");
  assert.equal(canvasCalls[0].direction, "ltr", "Canvas 2D direction must be pinned to ltr");
  assert.equal(ctx.direction, "inherit", "Canvas 2D direction must be restored after call");
});

test("app/rtl.css is strictly scoped, excludes Studio, enables HarfBuzz cursive shaping, and wires green Arabic flag", () => {
  const rtlCss = fs.readFileSync(path.join(APP_DIR, "rtl.css"), "utf8");
  assert.equal(cssContentRules(rtlCss), "");
  assert.ok(!rtlCss.includes(".tray") && !rtlCss.includes(".inspector") && !rtlCss.includes(".stage"));
  assert.ok(rtlCss.includes("letter-spacing: 0 !important"));
  assert.ok(rtlCss.includes('"rlig" 1'));
  assert.ok(rtlCss.includes("font-style: normal !important"));
  assert.ok(rtlCss.includes(".al-hud") && rtlCss.includes("direction: ltr !important"));

  const stripped = rtlCss.replace(/\/\*[\s\S]*?\*\//g, "");
  const blocks = stripped.split("}").map((s) => s.trim()).filter(Boolean);
  for (const block of blocks) {
    const prelude = block.split("{")[0].trim();
    for (const sel of splitTopLevelCommas(prelude)) {
      assert.ok(
        sel.includes('[dir="rtl"]') || sel.includes('[data-aim-cursive="true"]'),
        `Unscoped selector in rtl.css: ${sel}`
      );
    }
  }

  const mainSrc = fs.readFileSync(path.join(APP_DIR, "main.js"), "utf8");
  const langSrc = fs.readFileSync(path.join(APP_DIR, "language.js"), "utf8");
  assert.ok(mainSrc.includes('"ar"') && mainSrc.includes('"rtl.css"'));
  assert.ok(mainSrc.includes("/^\\\\/studio(\\\\/|$)/"));
  assert.ok(langSrc.includes('fill="#0b7a3e"') && langSrc.includes(">ع</text>"));
  assert.ok(!langSrc.includes("text-align: left"));
});
