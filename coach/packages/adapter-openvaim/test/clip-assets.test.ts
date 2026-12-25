import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { clipAssets, probe } from "../src/hooks/clip-assets.js";

// Made-up install with the same layout and minified style as openVaim's; no game data.
const skinned = (at: number) => `{pos:__aimB(${at},6),nrm:__aimB(${at},6),uv:__aimB(${at},4),idx:__aimB(${at},6),skinIndex:__aimB(${at},4),skinWeight:__aimB(${at},4)}`;
const SCRIPT =
  `const PD=[1,0],go={"jump":{"moving":[0],"t":__aimB(1,2),"q":__aimB(3,4)}},MC={"stand":{"t":__aimB(5,6),"q":__aimB(7,8)},"stand:vandal":{"t":__aimB(5,6),"q":__aimB(7,8)}},` +
  `TQ={"jump":{"source":"J","frames":2,"duration":.5,"ground":-0.02,"track":"jump","base":"stand"},"stand:vandal":{"source":"S","frames":1,"duration":0,"ground":-.02,"base":"stand:vandal"}},` +
  `Lg=${skinned(10)},Zw=["Skeleton","Root","R_WeaponPoint"],vw={parents:[-1,0,1],t:"AAAA",q:"AAAA"};` +
  `const fD={astra:{name:"Astra",verts:3,tris:1,layout:[0,88e3],mean:[1,2,3]}};const Ng=${skinned(20)};let x;` +
  `const Uo={vandal:{source:"GN",verts:3,tris:1,attach:{t:[0,0,0],q:[.5,-.5,.5,.5]},pos:__aimB(1,2),nrm:__aimB(1,2),uv:__aimB(1,2),idx:__aimB(1,2)}};`;

let root = "";
let exe = "";
const put = (rel: string, text = "x") => {
  const p = join(root, "resources", rel);
  mkdirSync(dirname(p), { recursive: true });
  writeFileSync(p, text);
};
beforeEach(() => {
  root = mkdtempSync(join(tmpdir(), "vaim-assets-"));
  exe = join(root, "openVaim.exe");
  for (const f of ["site/aim-maps/rook.glb", "base/basis/basis_transcoder.js", "base/basis/basis_transcoder.wasm", "base/img/vandal.ab.jpg", "base/img/bot-s0.ab.jpg", "base/aim-agents/astra.12.bin", "base/aim-agents/astra.12.albedo.jpg", "base/aim-weapons/sheriff.bin", "base/aim-viewmodel/sheriff.gun.png", "base/aim-viewmodel/sheriff.bin", "base/aim-viewmodel/reyna-player-arms.json", "base/aim-viewmodel/reyna-player-arms.bin", "base/aim-viewmodel/reyna-player-arms.png", "site/next/js/Abc_.models.bin"]) put(f);
  put("site/next/js/Abc_.js", SCRIPT);
  put("base/aim-viewmodel/sheriff.json", '{"gun":{"texture":"sheriff.gun.png"},"arms":{"texture":"../secret.png"}}');
});
afterEach(() => rmSync(root, { recursive: true, force: true }));

describe("clip assets", () => {
  it("finds the files and reads the rig without running the script", () => {
    expect(probe(exe).ok).toBe(true);
    const warnings: string[] = [];
    const a = clipAssets(exe, "Rook", ["Astra", "Hush"], { agent: "Reyna", weapons: ["Sheriff", "../x"] }, (m) => warnings.push(m));
    expect(Object.keys(a.files).sort()).toEqual(
      ["agent/astra.bin", "agent/astra.jpg", "agent/bot.jpg", "arms/reyna.bin", "arms/reyna.json", "basis/basis_transcoder.js", "basis/basis_transcoder.wasm", "gun.jpg", "map.glb", "models.bin", "tex/reyna-arms.png", "tex/sheriff.gun.png", "view/sheriff.bin", "view/sheriff.json"],
    );
    expect(a.rig).toMatchObject({ posed: [1, 0], phoenix: { pos: [10, 6] }, bot: { pos: [20, 6] }, gun: { attach: { q: [0.5, -0.5, 0.5, 0.5] } }, agents: { astra: { layout: [0, 88000] } } });
    expect(warnings).toEqual([expect.stringContaining("no baked light"), expect.stringContaining("no x in hand")]);
  });

  it("an openVaim update that changes the script costs the models, not the map", () => {
    put("site/next/js/Abc_.js", "export const nothing = 1;");
    const a = clipAssets(exe, "Rook", ["Astra"], { agent: null, weapons: [] });
    expect(a.rig).toBeNull();
    expect(a.files["map.glb"]).toBeTruthy();
  });

  it("refuses maps it does not have and names that are paths", () => {
    expect(() => clipAssets(exe, "Nowhere", [], { agent: null, weapons: [] })).toThrow(/aim-maps/);
    expect(() => clipAssets(exe, "../rook", [], { agent: null, weapons: [] })).toThrow(/bad map/);
    expect(probe(join(root, "none", "openVaim.exe")).ok).toBe(false);
  });

  it("takes the two web folders of a game that runs from source", () => {
    const game = [join(root, "resources", "site"), join(root, "resources", "base")] as const;
    expect(probe(game).ok).toBe(true);
    const read = (from: string | typeof game) => clipAssets(from, "Rook", ["Astra"], { agent: "Reyna", weapons: ["Sheriff"] });
    expect(read(game)).toEqual(read(exe));
  });
});
