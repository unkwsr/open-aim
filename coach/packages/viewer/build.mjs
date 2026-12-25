import { build } from "esbuild";

// viewer.js: minimap window. pov.js: 3D clip render window.
await build({
  entryPoints: { viewer: "src/page.ts", pov: "src/pov/page.ts" },
  bundle: true,
  format: "iife",
  platform: "browser",
  target: "chrome120",
  minify: process.argv.includes("--minify"),
  sourcemap: false,
  define: { "import.meta.url": "document.baseURI" }, // three.js loaders
  legalComments: "none",
  outdir: "dist",
  logLevel: "info",
});
