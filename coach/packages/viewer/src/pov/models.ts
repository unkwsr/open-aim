/** Draws openVaim's agent and gun models from the raw files Coach serves (format: adapter-openvaim clip-assets). */
import * as THREE from "three";

type Range = [number, number];
interface Mesh {
  pos: Range;
  nrm: Range;
  uv: Range;
  idx: Range;
}
/** Same shape as adapter-openvaim's AgentRig. */
export interface Rig {
  bones: string[];
  parents: number[];
  bindT: string;
  bindQ: string;
  posed: number[];
  poses: Record<string, { t: Range; q: Range }>;
  tracks: Record<string, { moving: number[]; t: Range; q: Range }>;
  motions: Record<string, { frames: number; duration: number; ground: number; track?: string; base: string }>;
  phoenix: Mesh & { skinIndex: Range; skinWeight: Range };
  bot: Mesh & { skinIndex: Range; skinWeight: Range };
  gun: Mesh & { attach: { t: number[]; q: number[] } };
  agents: Record<string, { verts: number; tris: number; layout: number[] }>;
}
export type Fetch = (name: string) => Promise<ArrayBuffer>;

const scaled = (a: ArrayLike<number>, by: number) => Float32Array.from(a, (v) => v / by);
const i16 = (b: ArrayBuffer, [at, len]: Range) => new Int16Array(b.slice(at, at + len));
const u16 = (b: ArrayBuffer, [at, len]: Range) => new Uint16Array(b.slice(at, at + len));
const b64 = (s: string) => new Int16Array(Uint8Array.from(atob(s), (c) => c.charCodeAt(0)).buffer);

/** The game's triangles wind the other way round. */
function flip(idx: Uint16Array): Uint16Array {
  const out = new Uint16Array(idx);
  for (let i = 0; i + 2 < idx.length; i += 3) [out[i + 1], out[i + 2]] = [idx[i + 2] ?? 0, idx[i + 1] ?? 0];
  return out;
}

function geometry(pos: Float32Array, nrm: Float32Array, uv: Float32Array, idx: Uint16Array): THREE.BufferGeometry {
  const g = new THREE.BufferGeometry();
  g.setAttribute("position", new THREE.BufferAttribute(pos, 3));
  g.setAttribute("normal", new THREE.BufferAttribute(nrm, 3));
  g.setAttribute("uv", new THREE.BufferAttribute(uv, 2));
  g.setIndex(new THREE.BufferAttribute(flip(idx), 1));
  return g;
}

export async function texture(get: Fetch, name: string): Promise<THREE.Texture> {
  const t = new THREE.Texture(await createImageBitmap(new Blob([await get(name)]), { colorSpaceConversion: "none", premultiplyAlpha: "none" }));
  t.flipY = false;
  t.colorSpace = THREE.SRGBColorSpace;
  t.wrapS = t.wrapT = THREE.RepeatWrapping;
  t.anisotropy = 8;
  t.generateMipmaps = true;
  t.minFilter = THREE.LinearMipmapLinearFilter;
  t.needsUpdate = true;
  return t;
}

const skin = (map: THREE.Texture) => new THREE.MeshLambertMaterial({ map, side: THREE.DoubleSide });

export class Agent {
  readonly root = new THREE.Group();
  private readonly bones: THREE.Bone[] = [];
  private readonly stage = new THREE.Group();
  private phase = 0;
  private lastT: number | null = null;

  constructor(
    private readonly rig: Rig,
    private readonly pack: ArrayBuffer,
    geo: THREE.BufferGeometry,
    map: THREE.Texture,
    inverses: THREE.Matrix4[] | undefined,
    gun: THREE.Object3D,
    outline: boolean,
  ) {
    const t = b64(rig.bindT);
    const q = scaled(b64(rig.bindQ), 32767);
    rig.parents.forEach((p, i) => {
      const b = new THREE.Bone();
      b.position.fromArray(t, i * 3);
      b.quaternion.fromArray(q, i * 4);
      this.bones.push(b);
      this.bones[p]?.add(b);
    });
    const root = this.bones[0];
    if (!root) throw new Error("rig has no bones");
    root.updateMatrixWorld(true);
    const skeleton = new THREE.Skeleton(this.bones, inverses);
    // UE skeleton (cm, Z up, left-handed) -> map space, facing +Z.
    this.stage.quaternion
      .setFromAxisAngle(new THREE.Vector3(0, 1, 0), -Math.PI / 2)
      .multiply(new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(1, 0, 0), -Math.PI / 2));
    this.stage.scale.set(0.01, -0.01, 0.01);
    this.stage.position.y = 0.02;
    const add = (m: THREE.Material) => {
      const mesh = new THREE.SkinnedMesh(geo, m);
      mesh.frustumCulled = false;
      this.stage.add(mesh);
      mesh.bind(skeleton, new THREE.Matrix4());
    };
    this.stage.add(root);
    add(skin(map));
    if (outline) {
      const red = new THREE.MeshBasicMaterial({ color: 0xff2a3c, side: THREE.BackSide });
      red.onBeforeCompile = (s) => {
        s.vertexShader = s.vertexShader.replace("#include <begin_vertex>", "vec3 transformed = position + normal * 1.1;");
      };
      add(red);
    }
    this.bones[rig.bones.indexOf("R_WeaponPoint")]?.add(gun);
    this.root.add(this.stage);
  }

  /** `t` ms of the round; the stride advances with it. */
  pose(name: string, t: number): void {
    const m = this.rig.motions[name] ?? this.rig.motions["stand:vandal"];
    const base = m && this.rig.poses[m.base];
    if (!m || !base) return;
    const p = i16(this.pack, base.t);
    const r = scaled(i16(this.pack, base.q), 32767);
    this.rig.posed.forEach((bone, i) => {
      this.bones[bone]?.position.fromArray(p, i * 3);
      this.bones[bone]?.quaternion.fromArray(r, i * 4);
    });
    this.phase += this.lastT === null ? 0 : Math.max(0, t - this.lastT) / 1000;
    this.lastT = t;
    const track = m.track ? this.rig.tracks[m.track] : undefined;
    if (!track || m.frames < 2 || m.duration <= 0) return;
    const tt = i16(this.pack, track.t);
    const tq = scaled(i16(this.pack, track.q), 32767);
    const at = ((this.phase % m.duration) / m.duration) * (m.frames - 1);
    const a = Math.floor(at);
    const b = (a + 1) % (m.frames - 1);
    const n = track.moving.length;
    const v = new THREE.Vector3();
    const q = new THREE.Quaternion();
    track.moving.forEach((i, k) => {
      const bone = this.bones[this.rig.posed[i] ?? -1];
      if (!bone) return;
      bone.position.fromArray(tt, (a * n + k) * 3).lerp(v.fromArray(tt, (b * n + k) * 3), at - a);
      bone.quaternion.fromArray(tq, (a * n + k) * 4).slerp(q.fromArray(tq, (b * n + k) * 4), at - a);
    });
  }
}

/** The Vandal in an agent's hand: the replay does not say which gun others hold. Bone space, cm. */
export async function loadGun(get: Fetch, rig: Rig, pack: ArrayBuffer): Promise<THREE.Group> {
  const g = new THREE.Group();
  const m = rig.gun;
  const geo = geometry(scaled(i16(pack, m.pos), 10), scaled(i16(pack, m.nrm), 32767), scaled(u16(pack, m.uv), 65535), u16(pack, m.idx));
  g.add(new THREE.Mesh(geo, skin(await texture(get, "gun.jpg"))));
  g.position.fromArray(m.attach.t);
  g.quaternion.fromArray(m.attach.q);
  return g;
}

/** An agent openVaim has no model of (yet) is drawn as its training bot. null: not even that could be read. */
export async function loadAgent(get: Fetch, files: string[], rig: Rig, pack: ArrayBuffer, agent: string, gun: THREE.Object3D, outline: boolean): Promise<Agent | null> {
  const own = agent.toLowerCase().replace(/[^a-z0-9]/g, "");
  const key = files.includes(`agent/${own}.jpg`) && (own === "phoenix" || rig.agents[own]) ? own : "bot";
  if (!files.includes(`agent/${key}.jpg`)) return null;
  const map = await texture(get, `agent/${key}.jpg`);
  let geo: THREE.BufferGeometry;
  let inverses: THREE.Matrix4[] | undefined;
  let index: Uint8Array;
  let weight: Uint8Array;
  if (key === "phoenix") {
    const m = rig.phoenix;
    geo = geometry(scaled(i16(pack, m.pos), 1), scaled(i16(pack, m.nrm), 32767), scaled(u16(pack, m.uv), 65535), u16(pack, m.idx));
    index = new Uint8Array(pack, ...m.skinIndex);
    weight = new Uint8Array(pack, ...m.skinWeight);
  } else if (key === "bot") {
    const m = rig.bot;
    const nrm = new Int8Array(pack, ...m.nrm);
    geo = geometry(scaled(i16(pack, m.pos), 10), scaled(nrm, 127), scaled(u16(pack, m.uv), 65535), u16(pack, m.idx));
    index = new Uint8Array(pack, ...m.skinIndex);
    weight = new Uint8Array(pack, ...m.skinWeight);
  } else {
    const d = rig.agents[key];
    if (!d) return null;
    const bin = await get(`agent/${key}.bin`);
    const [pos = 0, nrm = 0, uv = 0, si = 0, sw = 0, idx = 0, inv = 0] = d.layout;
    if (bin.byteLength !== inv + rig.bones.length * 64) throw new Error(`${key} model does not fit its table`);
    geo = geometry(
      scaled(i16(bin, [pos, d.verts * 6]), 10),
      scaled(new Int8Array(bin, nrm, d.verts * 3), 127),
      scaled(u16(bin, [uv, d.verts * 4]), 65535),
      u16(bin, [idx, d.tris * 6]),
    );
    index = new Uint8Array(bin, si, d.verts * 4);
    weight = new Uint8Array(bin, sw, d.verts * 4);
    const m = new Float32Array(bin.slice(inv));
    inverses = rig.bones.map((_, i) => new THREE.Matrix4().fromArray(m, i * 16));
  }
  geo.setAttribute("skinIndex", new THREE.BufferAttribute(new Uint8Array(index), 4));
  geo.setAttribute("skinWeight", new THREE.BufferAttribute(scaled(weight, 255), 4));
  return new Agent(rig, pack, geo, map, inverses, gun, outline);
}
