#!/usr/bin/env node
// game-files-v1: writes app/content-list.json (path + size of every file the setup leaves out). The installed game
// downloads the core files on first start (app/game-files.js), and each skin or map when the player picks it
// (app/content-store.js). Runs in `npm run build` (prebuild).
import fs from "node:fs";
import { contentFiles } from "./content-roots.mjs";
import { writeContentList } from "./content-groups.mjs";

writeContentList(contentFiles().map(({ rel, full, from }) => [rel, fs.statSync(full).size, from?.size]));
