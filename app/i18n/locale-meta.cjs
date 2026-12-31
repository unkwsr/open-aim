// Locale metadata for selective RTL UI layout, cursive HarfBuzz shaping, and UI-only translation scope.
// Arabic ("ar") uses uiOnly: true and canvasTranslate: false so Lobby, Settings, Notes, Results,
// Analytics, and History render in smooth RTL Arabic while in-round HUD, 3D overlays, Canvas charts,
// and the Studio map editor remain strictly untouched in English and LTR.

const RTL_SCRIPTS = new Set(["arab", "aran", "hebr", "thaa", "syrc", "nkoo", "adlm", "mand", "samr", "rohg"]);
const CURSIVE_RTL_SCRIPTS = new Set(["arab", "aran", "syrc", "nkoo", "adlm", "mand", "rohg"]);
const EXPLICIT_LTR_SCRIPTS = new Set([
  "latn", "cyrl", "deva", "guru", "beng", "gujr", "orya", "taml", "telu", "knda", "mlym",
  "sinh", "thai", "laoo", "tibt", "mymr", "geor", "armn", "ethi", "hans", "hant", "jpan", "kore", "grek",
]);

const PRIMARY_TO_RTL_SCRIPT = {
  ar: "arab",
  ckb: "arab",
  fa: "arab",
  prs: "arab",
  ps: "arab",
  sd: "arab",
  ug: "arab",
  ur: "arab",
  he: "hebr",
  iw: "hebr",
  yi: "hebr",
  ji: "hebr",
  dv: "thaa",
  syr: "syrc",
  nqo: "nkoo",
};

const HTML_LANG_OVERRIDES = {
  zh: "zh-CN",
  iw: "he",
  ji: "yi",
};

function parseBcp47(rawCode) {
  const cleaned = String(rawCode || "en").trim().replace(/_/g, "-") || "en";
  const parts = cleaned.split("-").filter(Boolean);
  const primary = (parts[0] || "en").toLowerCase();
  let explicitScript = "";
  for (let i = 1; i < parts.length; i++) {
    if (/^[A-Za-z]{4}$/.test(parts[i])) {
      explicitScript = parts[i].toLowerCase();
      break;
    }
  }
  return { cleaned, primary, explicitScript };
}

function getLocaleMeta(rawCode) {
  const { cleaned, primary, explicitScript } = parseBcp47(rawCode);
  let script = explicitScript;
  let dir = "ltr";

  if (explicitScript) {
    if (RTL_SCRIPTS.has(explicitScript)) dir = "rtl";
    else if (EXPLICIT_LTR_SCRIPTS.has(explicitScript)) dir = "ltr";
  } else if (Object.hasOwn(PRIMARY_TO_RTL_SCRIPT, primary)) {
    script = PRIMARY_TO_RTL_SCRIPT[primary];
    dir = "rtl";
  }

  const isRtl = dir === "rtl";
  const cursive = isRtl && CURSIVE_RTL_SCRIPTS.has(script);
  const isArabicScript = script === "arab" || script === "aran";
  const isCjkPunct = primary === "ja" || primary === "zh";

  // Focused UI scope for RTL: translate Lobby, Settings, Analytics, Results, History & Notes;
  // keep in-round gameplay HUD, Canvas 2D charts, and Studio internal map editor untouched in English & LTR.
  const uiOnly = isRtl;
  const canvasTranslate = !isRtl;

  const listJoin = isCjkPunct ? "、" : isArabicScript ? "، " : ", ";
  const sentenceJoin = isCjkPunct ? "" : " ";
  const stopMarks = isCjkPunct
    ? { ".": "。" }
    : isArabicScript
      ? { ";": "؛", "?": "؟" }
      : {};

  const htmlLang = HTML_LANG_OVERRIDES[cleaned] || HTML_LANG_OVERRIDES[primary] || cleaned;

  return {
    code: cleaned,
    primary,
    script: script || "latn",
    htmlLang,
    dir,
    cursive,
    uiOnly,
    canvasTranslate,
    listJoin,
    sentenceJoin,
    stopMarks,
  };
}

module.exports = {
  getLocaleMeta,
};
