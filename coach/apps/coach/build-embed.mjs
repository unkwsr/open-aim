// Bundles Coach into embed/, for scripts/build-coach.mjs, which makes the one file players download out of it.
// main.cjs (loaded by the game's main process), host.cjs (its utility process), worker.mjs, mcp.mjs (the server Claude
// and ChatGPT start), adapter.js, pov.js, viewer.js, preload.cjs, and DuckDB for this platform in node_modules.
// Run `pnpm run build` (adapter and viewer are built first). COACH_PLATFORM=win32-x64 builds for another system.
import { copyFileSync, cpSync, mkdirSync, readFileSync, realpathSync, rmSync } from "node:fs";
import { createRequire } from "node:module";
import { dirname, join } from "node:path";
import { build } from "esbuild";

const out = "embed";
const common = { bundle: true, platform: "node", target: "node22", logLevel: "warning", legalComments: "none", minify: true };
const metaUrl = {
  define: { "import.meta.url": "__coach_import_meta_url" },
  banner: { js: 'const __coach_import_meta_url = require("node:url").pathToFileURL(__filename).href;' },
};
rmSync(out, { recursive: true, force: true });
mkdirSync(out);

// No DuckDB here: anything that pulls it into the game's own process fails the build.
await build({ ...common, ...metaUrl, entryPoints: ["src/embed/main.ts"], outfile: `${out}/main.cjs`, format: "cjs", external: ["electron"] });
await build({ ...common, ...metaUrl, entryPoints: ["src/embed/host.ts"], outfile: `${out}/host.cjs`, format: "cjs", external: ["@duckdb/node-api"] });
await build({ ...common, entryPoints: ["src/main/preload.ts"], outfile: `${out}/preload.cjs`, format: "cjs", platform: "browser", external: ["electron"] });
await build({ ...common, entryPoints: ["../../packages/replay/src/worker.ts"], outfile: `${out}/worker.mjs`, format: "esm" });
await build({
  ...common,
  entryPoints: ["../../packages/mcp/src/main.ts"],
  outfile: `${out}/mcp.mjs`,
  format: "esm",
  external: ["@duckdb/node-api"],
  banner: { js: "import { createRequire as __cr } from 'node:module'; const require = __cr(import.meta.url);" },
});
if (/@duckdb\//.test(readFileSync(`${out}/main.cjs`, "utf8"))) throw new Error("main.cjs would load DuckDB in the game's own process");
copyFileSync("../../packages/adapter-openvaim/dist/adapter.js", `${out}/adapter.js`);
for (const f of ["viewer.js", "pov.js"]) copyFileSync(`../../packages/viewer/dist/${f}`, `${out}/${f}`);

// DuckDB: the three packages as a flat node_modules, without docs and type files.
const platform = process.env.COACH_PLATFORM || `${process.platform}-${process.arch}`;
let from = realpathSync("package.json");
for (const name of ["@duckdb/node-api", "@duckdb/node-bindings", `@duckdb/node-bindings-${platform}`]) {
  let dir = dirname(realpathSync(createRequire(from).resolve(name === `@duckdb/node-bindings-${platform}` ? `${name}/duckdb.node` : name)));
  while (JSON.parse(readJson(join(dir, "package.json"))).name !== name) dir = dirname(dir);
  cpSync(dir, join(out, "node_modules", name), { recursive: true, filter: (p) => !/(\.d\.ts|\.map|\.md)$/.test(p) && !/[\\/]node_modules$/.test(p.slice(dir.length)) });
  from = join(dir, "package.json");
}
function readJson(file) {
  try {
    return readFileSync(file, "utf8");
  } catch {
    return "{}";
  }
}
