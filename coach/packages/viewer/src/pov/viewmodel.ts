/**
 * First-person hands and gun (openVaim's view models, served by Coach). A model is a manifest plus one binary:
 * gun and arms share one layout (float position, normal, uv; byte bone index and weight; uint16 triangles) and
 * animations store 7 (position, quaternion) or, as "trs32", 10 floats per bone and frame. Centimetres, Z up.
 */
import * as THREE from "three";
import type { GameLook } from "@vaim-coach/contracts";
import { texture, type Fetch } from "./models.js";
import { verticalFov } from "./scene.js";

type Range = [number, number];
interface Part {
  verts: number;
  tris: number;
  texture?: string;
  groups?: { start: number; count: number; materialIndex: number }[];
}
interface Rigged extends Part {
  skeleton: { names: string[]; parents: number[]; t: number[]; q: number[] };
}
interface Anim {
  frames: number;
  duration: number;
  bones: number[];
  format?: string;
}
interface Manifest {
  toViewQuat: number[];
  camera: number[];
  attach: { bone: string; q: number[] };
  gun: Rigged;
  arms: Rigged;
  magazine?: Part;
  silencer?: Part;
  scope?: Part;
  optic?: Part;
  anims: Record<string, Anim>;
  offsets: Record<string, Range>;
  skinMaterials?: { materialMaps?: { map?: string | null }; baseColorFactor?: number[]; alphaMode?: string }[];
}

const json = async <T>(get: Fetch, name: string) => JSON.parse(new TextDecoder().decode(await get(name))) as T;

function geometry(bin: ArrayBuffer, at: number, part: Part): THREE.BufferGeometry {
  const { verts, tris } = part;
  const g = new THREE.BufferGeometry();
  const floats = (n: number) => {
    const a = new Float32Array(bin.slice(at, at + verts * n * 4));
    at += verts * n * 4;
    return new THREE.BufferAttribute(a, n);
  };
  const bytes = () => {
    const a = new Uint8Array(bin.slice(at, at + verts * 4));
    at += verts * 4;
    return a;
  };
  g.setAttribute("position", floats(3));
  g.setAttribute("normal", floats(3));
  g.setAttribute("uv", floats(2));
  g.setAttribute("skinIndex", new THREE.BufferAttribute(bytes(), 4));
  g.setAttribute("skinWeight", new THREE.BufferAttribute(Float32Array.from(bytes(), (v) => v / 255), 4));
  g.setIndex(new THREE.BufferAttribute(new Uint16Array(bin.slice(at, at + tris * 6)), 1));
  for (const x of part.groups ?? []) g.addGroup(x.start, x.count, x.materialIndex);
  return g;
}

function skeleton(s: Rigged["skeleton"]): { root: THREE.Bone; bones: THREE.Bone[] } {
  const bones = s.names.map((_, i) => {
    const b = new THREE.Bone();
    b.position.fromArray(s.t, i * 3);
    b.quaternion.fromArray(s.q, i * 4);
    return b;
  });
  s.parents.forEach((p, i) => bones[p]?.add(bones[i] as THREE.Bone));
  const root = bones[0];
  if (!root) throw new Error("view model has no bones");
  root.updateMatrixWorld(true);
  return { root, bones };
}

/** Sets the bones to the animation at `s` seconds; `add` (0..1) layers its movement on top instead. */
type Clip = (s: number, add?: number) => void;

function clip(m: Manifest, bin: ArrayBuffer, name: string, bones: THREE.Bone[]): (Clip & { duration: number }) | null {
  const a = m.anims[name];
  const at = m.offsets[`${name}.anim`];
  if (!a || !at) return null;
  const per = a.format === "trs32" ? 10 : 7;
  const stride = a.bones.length * per;
  const v = new Float32Array(bin.slice(at[0], at[0] + a.frames * stride * 4));
  if (v.length !== a.frames * stride) throw new Error(`${name} does not fit its table`);
  const p = new THREE.Vector3();
  const p2 = new THREE.Vector3();
  const q = new THREE.Quaternion();
  const q2 = new THREE.Quaternion();
  const play: Clip = (s, add) => {
    const f = a.frames < 2 || a.duration <= 0 ? 0 : Math.min(1, Math.max(0, s / a.duration)) * (a.frames - 1);
    const lo = Math.floor(f) * stride;
    const hi = Math.min(a.frames - 1, Math.floor(f) + 1) * stride;
    a.bones.forEach((b, i) => {
      const bone = bones[b];
      if (!bone) return;
      const k = i * per;
      p.fromArray(v, lo + k).lerp(p2.fromArray(v, hi + k), f % 1);
      q.fromArray(v, lo + k + 3).slerp(q2.fromArray(v, hi + k + 3), f % 1);
      if (add === undefined) {
        bone.position.copy(p);
        bone.quaternion.copy(q);
        return;
      }
      bone.position.addScaledVector(p.sub(p2.fromArray(v, k)), add);
      q.premultiply(q2.fromArray(v, k + 3).invert());
      bone.quaternion.multiply(q2.identity().slerp(q, add)).normalize();
    });
  };
  return Object.assign(play, { duration: a.duration });
}

export class ViewModel {
  private constructor(
    private readonly scene: THREE.Scene,
    private readonly camera: THREE.PerspectiveCamera,
    private readonly clips: Record<"idle" | "fire" | "walk" | "gunFire", (Clip & { duration: number }) | null>,
    private readonly muzzle: THREE.Object3D,
  ) {}

  static async load(get: Fetch, files: string[], gun: string, agent: string, look: GameLook): Promise<ViewModel | null> {
    if (!files.includes(`view/${gun}.json`)) return null;
    const [m, bin] = await Promise.all([json<Manifest>(get, `view/${gun}.json`), get(`view/${gun}.bin`)]);
    const own = files.includes(`arms/${agent}.json`);
    const armsM = own ? (await json<{ arms: Rigged }>(get, `arms/${agent}.json`)).arms : m.arms;
    if (armsM.skeleton.names.join() !== m.arms.skeleton.names.join()) throw new Error("arms do not fit the gun");
    const armsBin = own ? await get(`arms/${agent}.bin`) : bin;
    const start = (name: string) => {
      const r = m.offsets[name];
      if (!r) throw new Error(`${name} missing`);
      return r[0];
    };
    const tex = async (name: string | null | undefined) => (name && files.includes(`tex/${name}`) ? await texture(get, `tex/${name}`) : null);
    const mat = (map: THREE.Texture | null, color = 0xffffff) => new THREE.MeshStandardMaterial({ map, color: map ? color : 0x30343a, roughness: 0.6, metalness: 0.1, side: THREE.DoubleSide });

    // hand (mirror) > model space > arms skeleton > weapon bone > gun
    const hand = new THREE.Group();
    hand.scale.x = look.viewModel.hand === "left" ? -1 : 1;
    const space = new THREE.Group();
    space.quaternion.fromArray(m.toViewQuat);
    space.scale.setScalar(0.01);
    space.position.fromArray(m.camera).applyQuaternion(space.quaternion).multiplyScalar(-0.01);
    hand.add(space);

    const arms = skeleton(m.arms.skeleton);
    const armsMesh = new THREE.SkinnedMesh(geometry(armsBin, own ? 0 : start("arms.mesh"), armsM), mat(await tex(own ? `${agent}-arms.png` : armsM.texture)));
    space.add(arms.root, armsMesh);
    armsMesh.bind(new THREE.Skeleton(arms.bones), new THREE.Matrix4());

    const holder = new THREE.Group();
    holder.quaternion.fromArray(m.attach.q);
    (arms.bones[m.arms.skeleton.names.indexOf(m.attach.bone)] ?? space).add(holder);
    const rig = skeleton(m.gun.skeleton);
    holder.add(rig.root);
    const bones = new THREE.Skeleton(rig.bones);
    const skins = m.skinMaterials
      ? await Promise.all(
          m.skinMaterials.map(async (s) => {
            const x = mat(await tex(s.materialMaps?.map));
            x.visible = s.alphaMode !== "MASK" || !!x.map;
            return x;
          }),
        )
      : null;
    for (const [name, part] of [["gun", m.gun], ["magazine", m.magazine], ["silencer", m.silencer], ["scope", m.scope], ["optic", m.optic]] as const) {
      if (!part || !m.offsets[`${name}.mesh`]) continue;
      const mesh = new THREE.SkinnedMesh(geometry(bin, start(`${name}.mesh`), part), part.groups && skins ? skins : (skins?.[0] ?? mat(await tex(part.texture ?? m.gun.texture))));
      holder.add(mesh);
      mesh.bind(bones, new THREE.Matrix4());
    }
    hand.traverse((o) => (o.frustumCulled = false));

    const scene = new THREE.Scene();
    scene.add(hand, new THREE.HemisphereLight(0xffffff, 0x8a8078, 2.4));
    const sun = new THREE.DirectionalLight(0xfff2e0, 1.8);
    sun.position.set(0.6, 1, 0.8);
    scene.add(sun);
    const aspect = look.view.cameraAspect;
    const camera = new THREE.PerspectiveCamera(verticalFov(aspect, look.viewModel.fov), aspect, 0.01, 10);
    const muzzle = new THREE.PointLight(0xffc36b, 0, 3);
    (rig.bones[m.gun.skeleton.names.indexOf("Muzzle")] ?? holder).add(muzzle);
    return new ViewModel(
      scene,
      camera,
      { idle: clip(m, bin, "armsIdle", arms.bones), fire: clip(m, bin, "armsFire", arms.bones), walk: clip(m, bin, "armsWalk", arms.bones), gunFire: clip(m, bin, "gunFire", rig.bones) },
      muzzle,
    );
  }

  /** `sinceShot`: seconds since the last own shot (Infinity: none). `walk`: 0 standing … 1 running. */
  draw(renderer: THREE.WebGLRenderer, t: number, sinceShot: number, walk: number): void {
    const { idle, fire, gunFire, walk: step } = this.clips;
    if (fire && sinceShot < fire.duration) fire(sinceShot);
    else idle?.(0);
    gunFire?.(Math.min(sinceShot, gunFire.duration));
    if (step && walk > 0) step((t / 1000) % step.duration, walk);
    (this.muzzle as THREE.PointLight).intensity = sinceShot < 0.05 ? 3 : 0;
    renderer.autoClear = false;
    renderer.clearDepth();
    renderer.render(this.scene, this.camera);
    renderer.autoClear = true;
  }
}
