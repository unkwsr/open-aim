// Map, agent and gun files of the user's openVaim install, for Coach's 3D clip renderer. Node only, read-only:
// nothing is copied, changed or shipped (rules 1 and 8). Not part of the in-page bundle.
// Layout: resources/{site,base}/aim-maps/<map>.glb + .lightmaps.json + .lightmap.packed.{irr,sh}.png,
// aim-agents/<agent>.<hash>.{bin,albedo.jpg}, basis/ (KTX2 transcoder). Map space is metres, Y up, (x,y,z) = UE (Y,Z,-X)/100.
// First person: aim-viewmodel/<gun>.{json,bin} (gun + Phoenix arms + animations), <agent>-player-arms.* for agents with own arms.
// Skeleton, poses and the Phoenix/Vandal meshes sit in a "model pack" next to one hashed script, as __aimB(offset, bytes).
import { existsSync, readdirSync, readFileSync } from "node:fs";
import { basename, dirname, join } from "node:path";
import type { ProbeResult } from "@vaim-coach/contracts";
import { fail, ok } from "./types.js";

/** [byte offset, byte length] in the model pack. */
export type PackRange = [number, number];
export interface PackClip {
  moving: number[];
  t: PackRange;
  q: PackRange;
}
export interface PackMesh {
  pos: PackRange;
  nrm: PackRange;
  uv: PackRange;
  idx: PackRange;
}
export interface AgentRig {
  bones: string[];
  parents: number[];
  /** base64 Int16: bind translations (cm) and quaternions (/32767). */
  bindT: string;
  bindQ: string;
  /** Bones a pose stores, in order. */
  posed: number[];
  poses: Record<string, { t: PackRange; q: PackRange }>;
  tracks: Record<string, PackClip>;
  motions: Record<string, { frames: number; duration: number; ground: number; track?: string; base: string }>;
  phoenix: PackMesh & { skinIndex: PackRange; skinWeight: PackRange };
  /** Training bot: stands in for agents openVaim has no model of yet. */
  bot: PackMesh & { skinIndex: PackRange; skinWeight: PackRange };
  gun: PackMesh & { attach: { t: number[]; q: number[] } };
  agents: Record<string, { verts: number; tris: number; layout: number[] }>;
}
export interface ClipAssets {
  map: string;
  /** null: agent models could not be read, the renderer draws plain bodies. */
  rig: AgentRig | null;
  /** Name the renderer asks for -> absolute path in the install. */
  files: Record<string, string>;
}

/** The balanced {...} or [...] that starts at `at`. */
function balanced(s: string, at: number): string {
  const open = s[at];
  const close = open === "{" ? "}" : "]";
  let depth = 0;
  for (let i = at; i < s.length; i++) {
    if (s[i] === open) depth++;
    else if (s[i] === close && --depth === 0) return s.slice(at, i + 1);
  }
  throw new Error("unbalanced literal");
}

/** Minified object literal (numbers, strings, __aimB calls) -> JSON. No code is run. */
function literal<T>(s: string, anchor: string | RegExp, what: string): T {
  const at = typeof anchor === "string" ? s.indexOf(anchor) : s.search(anchor);
  if (at < 0) throw new Error(`${what} not found`);
  const text = balanced(s, at)
    .replace(/__aimB\((\d+),(\d+)\)/g, "[$1,$2]")
    .replace(/([{,])([A-Za-z_]\w*):/g, '$1"$2":')
    .replace(/([[,:]-?)\.(\d)/g, "$10.$2");
  return JSON.parse(text) as T;
}

export function parseRig(js: string): AgentRig {
  const bonesAt = js.indexOf('["Skeleton","Root",');
  if (bonesAt < 0) throw new Error("bones not found");
  const bones = JSON.parse(balanced(js, bonesAt)) as string[];
  const bind = literal<{ parents: number[]; t: string; q: string }>(js.slice(bonesAt), "{parents:[", "bind pose");
  const posed = /=(\[[\d,]+\]),\w+=\{"jump":\{"moving":/.exec(js)?.[1];
  if (!posed) throw new Error("posed bones not found");
  const rig: AgentRig = {
    bones,
    parents: bind.parents,
    bindT: bind.t,
    bindQ: bind.q,
    posed: JSON.parse(posed) as number[],
    tracks: literal(js, '{"jump":{"moving":', "tracks"),
    poses: literal(js, '{"stand":{"t":', "poses"),
    motions: literal(js, '{"jump":{"source":', "motions"),
    phoenix: literal(js, /\{pos:__aimB\(\d+,\d+\),nrm:[^{}]*?skinWeight:__aimB\(\d+,\d+\)\},\w+=\["Skeleton"/, "phoenix mesh"),
    bot: literal(js, /\{pos:__aimB\(\d+,\d+\),nrm:[^{}]*?skinWeight:__aimB\(\d+,\d+\)\};/, "bot mesh"),
    gun: literal(js, /\{source:"[^"]*",verts:\d+,tris:\d+,attach:/, "gun mesh"),
    agents: literal(js, /\{astra:\{name:/, "agent table"),
  };
  if (bones.length !== rig.parents.length || !rig.motions["stand:vandal"] || !rig.poses["stand:vandal"]) throw new Error("skeleton does not fit");
  return rig;
}

/** The game's exe (its files are in resources/ next to it), or its two web folders, site first (a game run from source). */
export type GameInstall = string | readonly [site: string, base: string];
type Roots = readonly [site: string, base: string];
export const webRoots = (game: GameInstall): Roots => (typeof game === "string" ? [join(dirname(game), "resources", "site"), join(dirname(game), "resources", "base")] : game);
const find = (roots: Roots, rel: string) => roots.map((r) => join(r, rel)).find(existsSync);
const list = (dir: string) => (existsSync(dir) ? readdirSync(dir) : []);

function findRig(roots: Roots): { rig: AgentRig; pack: string } {
  const dir = join(roots[0], "next", "js");
  for (const f of list(dir)) {
    if (!f.endsWith(".models.bin")) continue;
    const script = join(dir, f.replace(/\.models\.bin$/, ".js"));
    if (existsSync(script)) return { rig: parseRig(readFileSync(script, "utf8")), pack: join(dir, f) };
  }
  throw new Error("model pack not found");
}

/** "KAY/O" -> "kayo". */
export const agentKey = (agent: string) => agent.toLowerCase().replace(/[^a-z0-9]/g, "");

/** Gun + arms manifest, binary and every texture the manifest names. */
function viewModel(roots: Roots, gun: string, files: Record<string, string>): void {
  const stem = gun === "vandal" ? "default-vandal" : gun;
  const manifest = find(roots, `aim-viewmodel/${stem}.json`);
  const bin = find(roots, `aim-viewmodel/${stem}.bin`);
  if (!manifest || !bin) throw new Error("openVaim has no such view model");
  const m = JSON.parse(readFileSync(manifest, "utf8")) as Record<string, { texture?: unknown } | undefined> & { skinMaterials?: { materialMaps?: { map?: unknown } }[] };
  const names = [...["gun", "arms", "magazine", "silencer", "scope", "optic"].map((p) => m[p]?.texture), ...(m.skinMaterials ?? []).map((s) => s.materialMaps?.map)];
  for (const n of names) {
    if (typeof n !== "string" || basename(n) !== n) continue;
    const p = find(roots, `aim-viewmodel/${n}`);
    if (p) files[`tex/${n}`] = p;
  }
  files[`view/${gun}.json`] = manifest;
  files[`view/${gun}.bin`] = bin;
}

/** `map`: replay map name ("Rook"), which openVaim uses as file name. */
export function clipAssets(game: GameInstall, map: string, agents: string[], own: { agent: string | null; weapons: string[] }, onWarn: (msg: string) => void = () => {}): ClipAssets {
  const roots = webRoots(game);
  const id = map.toLowerCase();
  if (!/^[a-z0-9_-]+$/.test(id)) throw new Error(`bad map name ${map}`);
  const files: Record<string, string> = {};
  const need = (name: string, rel: string) => {
    const p = find(roots, rel);
    if (!p) throw new Error(`openVaim has no ${rel}`);
    files[name] = p;
  };
  need("map.glb", `aim-maps/${id}.glb`);
  for (const f of ["basis_transcoder.js", "basis_transcoder.wasm"]) need(`basis/${f}`, `basis/${f}`);
  try {
    need("lightmaps.json", `aim-maps/${id}.lightmaps.json`);
    need("irr.png", `aim-maps/${id}.lightmap.packed.irr.png`);
    need("sh.png", `aim-maps/${id}.lightmap.packed.sh.png`);
  } catch (e) {
    for (const f of ["lightmaps.json", "irr.png", "sh.png"]) Reflect.deleteProperty(files, f);
    onWarn(`no baked light: ${String(e)}`);
  }
  for (const w of new Set(own.weapons.map(agentKey))) {
    try {
      viewModel(roots, w, files);
    } catch (e) {
      onWarn(`no ${w} in hand: ${String(e)}`);
    }
  }
  const me = agentKey(own.agent ?? "");
  const arms = find(roots, `aim-viewmodel/${me}-player-arms.json`);
  const skin = find(roots, `aim-viewmodel/${me === "jett" ? "blackmarket-butterfly-jett-arms" : `${me}-player-arms`}.png`);
  const mesh = find(roots, `aim-viewmodel/${me}-player-arms.bin`);
  if (arms && skin && mesh) Object.assign(files, { [`arms/${me}.json`]: arms, [`arms/${me}.bin`]: mesh, [`tex/${me}-arms.png`]: skin });
  let rig: AgentRig | null = null;
  try {
    const found = findRig(roots);
    rig = found.rig;
    files["models.bin"] = found.pack;
    for (const dir of roots) {
      for (const f of list(join(dir, "img"))) {
        const m = /^(phoenix|vandal|bot-s0)\.[^.]+\.jpg$/.exec(f);
        if (m) files[m[1] === "vandal" ? "gun.jpg" : `agent/${m[1] === "phoenix" ? "phoenix" : "bot"}.jpg`] = join(dir, "img", f);
      }
      const have = list(join(dir, "aim-agents"));
      for (const a of new Set(agents.map(agentKey))) {
        const bin = have.find((f) => new RegExp(`^${a}\\.[^.]+\\.bin$`).test(f));
        if (!bin) continue;
        files[`agent/${a}.bin`] = join(dir, "aim-agents", bin);
        files[`agent/${a}.jpg`] = join(dir, "aim-agents", `${basename(bin, ".bin")}.albedo.jpg`);
      }
    }
  } catch (e) {
    onWarn(`no agent models: ${String(e)}`);
  }
  return { map: id, rig, files };
}

export function probe(game: GameInstall): ProbeResult {
  try {
    const maps = webRoots(game).flatMap((r) => list(join(r, "aim-maps"))).filter((f) => f.endsWith(".glb"));
    return maps.length > 0 ? ok(`${maps.length} maps`) : fail("no maps in the openVaim install");
  } catch (e) {
    return fail(String(e));
  }
}
