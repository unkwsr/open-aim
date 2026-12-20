// game-files-v1: where each folder the setup leaves out comes from on this PC, and where it goes under resources/.
// Must match CONTENT_ROOTS in app/game-files.js. Native packs come from native-push (AIMVAL_NATIVE_ROOT overrides).
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const original = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const nativeRoot = path.resolve(process.env.AIMVAL_NATIVE_ROOT || path.join(original, "..", "native-push"));

export const CONTENT = [
  { to: "site/aim-maps", from: path.join(original, "app", "site", "aim-maps") },
  { to: "site/aim-viewmodel", from: path.join(original, "app", "site", "aim-viewmodel") },
  // _work = the importer's scratch folder, never shipped.
  { to: "native/assets-local", from: path.join(nativeRoot, "assets-local"), skipTop: new Set(["_work"]) },
];

export const isContentPath = (rel) => CONTENT.some(({ to }) => rel.startsWith(to + "/"));

// [{ rel (under resources/), full }] for every content file, sorted.
export function contentFiles() {
  const out = [];
  for (const root of CONTENT) {
    const from = fs.realpathSync(root.from);
    const walk = (dir) => {
      for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
        if (dir === from && root.skipTop?.has(e.name)) continue;
        if (e.name === "source.json" || e.name.endsWith(".part")) continue;
        const full = path.join(dir, e.name);
        if (e.isDirectory()) walk(full);
        else if (e.isFile()) out.push({ rel: root.to + "/" + path.relative(from, full).split(path.sep).join("/"), full });
      }
    };
    walk(from);
  }
  return out.sort((a, b) => (a.rel < b.rel ? -1 : a.rel > b.rel ? 1 : 0));
}
