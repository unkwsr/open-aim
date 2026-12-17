// The rules of a stylesheet that put English text on the page (content: "Score"), each inside the
// @media / @supports blocks it sits in, the rest of its declarations left out:
//   @media (min-width: 1180px){.al-ps::after{content:"Pick a target to jump the replay to it"}}
// The game window adds its stylesheets with insertCSS, which document.styleSheets does not list, so
// the translator (runtime.js) could not see these lines; main.js sends them along in the language pack.
const TEXT_CONTENT = /(?:^|[;{\s])content\s*:\s*("(?:[^"\\]|\\.)*[A-Za-z]{2}(?:[^"\\]|\\.)*")/;

function cssContentRules(css) {
  css = css.replace(/\/\*[\s\S]*?\*\//g, "");
  const out = [];
  const open = []; // { prelude, bodyStart } of every block we are in
  let start = 0; // where the next prelude starts
  for (let i = 0; i < css.length; i++) {
    const c = css[i];
    if (c === '"' || c === "'") { // strings may hold braces and semicolons
      for (i++; i < css.length && css[i] !== c; i++) if (css[i] === "\\") i++;
      continue;
    }
    if (c === "{") { open.push({ prelude: css.slice(start, i).trim(), bodyStart: i + 1 }); start = i + 1; }
    else if (c === ";") start = i + 1;
    else if (c === "}") {
      const block = open.pop();
      start = i + 1;
      if (!block) continue;
      const body = css.slice(block.bodyStart, i);
      if (body.includes("{")) continue; // only innermost blocks hold declarations
      const m = TEXT_CONTENT.exec(body);
      if (!m || block.prelude.startsWith("@")) continue;
      let rule = `${block.prelude}{content:${m[1]}}`;
      for (let k = open.length - 1; k >= 0; k--) {
        const outer = open[k].prelude;
        if (/^@(media|supports)\b/i.test(outer)) rule = `${outer}{${rule}}`;
        else if (!outer.startsWith("@")) { rule = null; break; } // nested style rules: not used here, skip
      }
      if (rule) out.push(rule);
    }
  }
  return out.join("\n");
}

module.exports = { cssContentRules };
