// game-files-v1: where each folder the setup leaves out comes from on this PC, and where it goes under resources/.
// Must match CONTENT_ROOTS in app/game-files.js. Native packs come from native-push (AIMVAL_NATIVE_ROOT overrides).
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { builtInSkins, packSkins, packSkinOf } from "./content-groups.mjs";

const original = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const nativeRoot = path.resolve(process.env.AIMVAL_NATIVE_ROOT || path.join(original, "..", "native-push"));

export const CONTENT = [
  { to: "site/aim-maps", from: path.join(original, "app", "site", "aim-maps") },
  { to: "site/aim-viewmodel", from: path.join(original, "app", "site", "aim-viewmodel") },
  // _work = the importer's scratch folder, never shipped.
  { to: "site/media", from: path.join(original, "app", "site", "media") },
  { to: "base/aim-maps", from: path.join(original, "base", "aim-maps") },
  { to: "native/assets-local", from: path.join(nativeRoot, "assets-local"), skipTop: new Set(["_work"]) },
];

export const isContentPath = (rel) => CONTENT.some(({ to }) => rel.startsWith(to + "/"));

// native/assets-local also holds files imported on this PC from the player's own VALORANT. Those must never be listed for
// download or packed for a release, whatever they are called, so only what content-published.json names is content:
// a path, or a folder ending in "/". assets-local/aim-maps is left out on purpose: its HD textures are
// only read when a map pack is built, and are inside the pack.
// Everything else there stays on this PC. Add new openVaim content to that file.
const LOCAL = "native/assets-local/";
const published = JSON.parse(fs.readFileSync(new URL("./content-published.json", import.meta.url), "utf8"));
const publishedFiles = new Set(published.filter(p => !p.endsWith("/"))), publishedFolders = published.filter(p => p.endsWith("/"));
// skins.json marks a PC with imported files. Its kill banners may be re-extracted under the published names, so a release
// must take those from the published files.
const imported = fs.existsSync(path.join(nativeRoot, "assets-local", "skins.json"));
// Without that mark, the skins data/skins/collection.json and Collection name are content too, and so is what they share.
const SHARED = ["agents-extracted/hush/", "aim-ui/collection/", "aim-viewmodel/ares-ambient.cube", "aim-viewmodel/hush-player-arms.", "content/agents/hush.pack",
  "content/aim-viewmodel/hush-", "content/audio/aim-audio/hush/", "content/finishers/hush-", "local/loading/faces/", "ui/killbanner/"];
const ofSkin = imported ? () => null : packSkinOf([...packSkins(), ...builtInSkins().map(s => ({ ...s, media: [] }))]);
function staysHere(rel) {
  if (!rel.startsWith(LOCAL)) return false;
  const name = rel.slice(LOCAL.length);
  if (imported && name.startsWith("ui/killbanner/")) return true;
  if (!imported && (SHARED.some(start => name.startsWith(start)) || ofSkin(rel))) return false;
  return !publishedFiles.has(name) && !publishedFolders.some(folder => name.startsWith(folder));
}

// small-packs-v1: AIMVAL_SMALL_ROOT = the output of scripts/compress-packs.mjs; its originals must not have changed since.
// from = the original's sha256 and size: older installs have that file and keep it.
const smallRoot = process.env.AIMVAL_SMALL_ROOT ? path.resolve(process.env.AIMVAL_SMALL_ROOT) : null;
const small = smallRoot ? JSON.parse(fs.readFileSync(path.join(smallRoot, "small.json"), "utf8")) : {};
function smallest(rel, full) {
  const s = small[rel];
  if (!s?.small) return { rel, full };
  const copy = path.join(smallRoot, ...rel.split("/")), now = fs.statSync(full);
  if (now.size !== s.size || now.mtimeMs !== s.mtimeMs || fs.statSync(copy, { throwIfNoEntry: false })?.size !== s.small)
    throw new Error(`${rel} changed since its smaller copy was made. Run scripts/compress-packs.mjs again.`); // a skin's copies refer to each other
  return { rel, full: copy, from: { sha256: s.sha256, size: s.size } };
}

// [{ rel (under resources/), full, from? }] for every content file, sorted.
export function contentFiles() {
  const out = [], left = new Map();
  for (const root of CONTENT) {
    const from = fs.realpathSync(root.from);
    const walk = (dir) => {
      for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
        if (dir === from && root.skipTop?.has(e.name)) continue;
        if (e.name === "source.json" || e.name.endsWith(".part")) continue;
        const full = path.join(dir, e.name);
        if (e.isDirectory()) walk(full);
        else if (e.isFile()) {
          const rel = root.to + "/" + path.relative(from, full).split(path.sep).join("/");
          if (!staysHere(rel)) out.push(smallest(rel, full));
          else { const folder = path.posix.dirname(rel); left.set(folder, (left.get(folder) || 0) + 1); }
        }
      }
    };
    walk(from);
  }
  if (left.size) {
    const top = [...left].sort((a, b) => b[1] - a[1]);
    console.warn(`Left out ${top.reduce((n, x) => n + x[1], 0)} local files that scripts/content-published.json does not name, in ${top.length} folders:\n  ` +
      top.slice(0, 15).map(([folder, n]) => `${folder} (${n})`).join("\n  "));
  }
  return out.sort((a, b) => (a.rel < b.rel ? -1 : a.rel > b.rel ? 1 : 0));
}
