import { build } from "esbuild";

await build({
  entryPoints: ["src/page.ts"],
  bundle: true,
  format: "iife",
  platform: "browser",
  target: "chrome120",
  minify: process.argv.includes("--minify"),
  sourcemap: false,
  legalComments: "none",
  outfile: "dist/adapter.js",
  logLevel: "info",
});
