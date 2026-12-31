// Text of the windows that open before the game page does (first download, skin updates, startup errors).
// The language chosen in Settings is stored in the page, which does not exist yet, so these follow the
// system language. Lines come from the i18n catalog; a line it lacks stays in English.
const fs = require("node:fs");
const path = require("node:path");

const CATALOGS = [[/^es(-|$)/i, "es-419"]];

// Returns t(line, ...values): the translated line with each {} replaced by the next value.
function startupText(locale) {
  const code = CATALOGS.find(([re]) => re.test(locale || ""))?.[1];
  let strings = {};
  try { if (code) strings = JSON.parse(fs.readFileSync(path.join(__dirname, "i18n", `${code}.json`), "utf8")); } catch {}
  const t = (line, ...values) => {
    let i = 0;
    return (Object.hasOwn(strings, line) ? strings[line] : line).replace(/\{\}/g, () => String(values[i++] ?? ""));
  };
  t.lang = code || "en";
  return t;
}

module.exports = { startupText };
