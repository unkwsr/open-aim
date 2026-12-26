// The pause menu must open even when the browser never answers decode() (page behind another window).
const assert = require("node:assert"), path = require("node:path"), fs = require("node:fs");
(async () => {
  const file = path.join(__dirname, "../app/site/local/native-game-bridge.mjs");
  const source = fs.readFileSync(file, "utf8");
  const { pictureReady } = await import("data:text/javascript;base64," + Buffer.from(source.match(/export function pictureReady[\s\S]*?\r?\n}\r?\n/)[0]).toString("base64"));
  const took = async (decode) => { const t = Date.now(); await pictureReady({ decode }, 80); return Date.now() - t; };
  assert(await took(() => new Promise(() => {})) >= 70, "a silent decode ends by itself");
  assert(await took(() => Promise.resolve()) < 60, "a ready picture does not wait");
  assert(await took(() => Promise.reject(new Error("broken"))) < 60, "a broken picture does not wait");
  assert(await took(() => { throw new Error("no image"); }) < 60, "a throwing decode does not wait");
  assert(!/await freezeImg\.decode/.test(source), "nothing waits for the bare decode()");
  console.log("pause picture: ok");
})().catch((error) => { console.error(error); process.exit(1); });
