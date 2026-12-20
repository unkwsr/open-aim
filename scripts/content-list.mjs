#!/usr/bin/env node
// game-files-v1: writes app/content-list.json (path + size of every file the setup leaves out). The installed game
// checks these on start and downloads what is missing (app/game-files.js). Runs in `npm run build` (prebuild).
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { contentFiles } from "./content-roots.mjs";

const appDir = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..", "app");
const files = contentFiles().map(({ rel, full }) => [rel, fs.statSync(full).size]);
fs.writeFileSync(path.join(appDir, "content-list.json"), JSON.stringify({ format: 1, files }));
const gb = files.reduce((n, f) => n + f[1], 0) / 1073741824;
console.log(`content-list.json: ${files.length} files, ${gb.toFixed(2)} GB left out of the setup.`);
