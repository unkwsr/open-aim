/** The 3D side of the match player: the map, the players, the hands, and a camera at the own eye. */
import * as THREE from "three";
import type { Vec3 } from "@vaim-coach/contracts";
import { rayError, type Pose } from "../interp.js";
import type { HudState } from "./hud.js";
import { loadMap } from "./map.js";
import { loadAgent, loadGun, type Agent, type Fetch, type Rig } from "./models.js";
import type { Motion } from "./motion.js";
import { aimDir, cameraTurn, gunAt, motionFor, ORIGIN_M, toMap, verticalFov, type PovMark, type PovMatch, type PovSetup, WALL_M, wallTurn } from "./scene.js";
import { ViewModel } from "./viewmodel.js";

const key = (s: string | null | undefined) => (s ?? "").toLowerCase().replace(/[^a-z0-9]/g, "");
type Place = Omit<Pose, "alive">;
type Body = { root: THREE.Object3D; agent: Agent | null };

/** Stand-in when the install has no model for an agent. */
function plainBody(color: number): THREE.Object3D {
  const g = new THREE.Group();
  const mat = new THREE.MeshLambertMaterial({ color });
  const body = new THREE.Mesh(new THREE.CapsuleGeometry(0.28, 1, 6, 16), mat);
  body.position.y = 0.8;
  const head = new THREE.Mesh(new THREE.SphereGeometry(0.14, 16, 12), mat);
  head.position.y = 1.72;
  g.add(body, head);
  return g;
}

/** Plain shapes: no ability models in openVaim. Seen from inside too, as in the game. */
const SMOKE = new THREE.MeshLambertMaterial({ color: 0x8d93a6, side: THREE.DoubleSide });
const WALL = new THREE.MeshLambertMaterial({ color: 0x9fdcd6 });

/** Speed over ground (m/s) and its direction relative to the view. */
function moved(motion: Motion, guid: string, t: number, p: Place): { speed: number; rel: number } {
  const a = motion.poseAt(guid, t - 60);
  const b = motion.poseAt(guid, t + 60);
  const s = ((a ? 60 : 0) + (b ? 60 : 0)) * 0.1; // cm per ms -> m/s
  const vx = s ? ((b ?? p).pos[0] - (a ?? p).pos[0]) / s : 0;
  const vy = s ? ((b ?? p).pos[1] - (a ?? p).pos[1]) / s : 0;
  return { speed: Math.hypot(vx, vy), rel: (Math.atan2(vy, vx) * 180) / Math.PI - p.yaw };
}

export class Stage {
  readonly canvas: HTMLCanvasElement;
  private readonly renderer: THREE.WebGLRenderer;
  private readonly scene = new THREE.Scene();
  private readonly camera: THREE.PerspectiveCamera;
  private readonly bodies = new Map<string, Body>();
  private readonly hands = new Map<string, ViewModel>();
  private readonly zones: { mesh: THREE.Mesh; from: number; to: number }[] = [];
  private readonly smoke = new THREE.SphereGeometry(1, 32, 20);
  private readonly wall = new THREE.BoxGeometry(1, WALL_M.height, WALL_M.depth);
  private data: PovMatch | null = null;
  private motion: Motion | null = null;

  constructor(
    private readonly setup: PovSetup,
    private readonly get: Fetch,
    private readonly warn: (msg: string) => void,
  ) {
    this.renderer = new THREE.WebGLRenderer({ antialias: true, powerPreference: "high-performance" });
    this.canvas = this.renderer.domElement;
    const aspect = setup.look.view.cameraAspect;
    this.camera = new THREE.PerspectiveCamera(verticalFov(aspect), aspect, 0.03, 600);
    this.camera.rotation.order = "YXZ";
    this.scene.background = new THREE.Color(0x9fc4e6);
    this.scene.add(new THREE.HemisphereLight(0xffffff, 0x9a948c, 2.6));
    const sun = new THREE.DirectionalLight(0xfff3e0, 1.6);
    sun.position.set(0.5, 1, 0.3);
    this.scene.add(sun);
  }

  async loadMap(): Promise<void> {
    this.scene.add(await loadMap(this.get, this.renderer, this.setup.files));
  }

  /** Players and the gun needed at `t`; the other guns follow in the background. */
  async loadMatch(data: PovMatch, motion: Motion, t: number): Promise<void> {
    this.data = data;
    this.motion = motion;
    const rig = data.rig as Rig | null;
    const pack = rig ? this.get("models.bin") : null;
    const bodies = data.players.filter((p) => p.guid !== data.me).map(async (p) => {
      const enemy = p.team === "enemy";
      let agent: Agent | null = null;
      try {
        if (rig && pack) agent = await loadAgent(this.get, data.files, rig, await pack, p.agent ?? "", await loadGun(this.get, rig, await pack), enemy);
      } catch (e) {
        this.warn(`agent ${p.agent}: ${String(e)}`);
      }
      const root = agent?.root ?? plainBody(enemy ? 0xe0483e : 0x3fa7d6);
      root.visible = false;
      this.scene.add(root);
      this.bodies.set(p.guid, { root, agent });
    });
    for (const z of data.zones) this.addZone(z);
    const arms = key(data.players.find((p) => p.guid === data.me)?.agent);
    const addGun = async (gun: string) => {
      if (!gun || this.hands.has(gun)) return;
      try {
        const v = await ViewModel.load(this.get, data.files, gun, arms, this.setup.look);
        if (v) this.hands.set(gun, v);
      } catch (e) {
        this.warn(`hands ${gun}: ${String(e)}`);
      }
    };
    await Promise.all([...bodies, addGun(key(gunAt(data.shots, this.round(t), t)))]);
    void (async () => {
      for (const g of new Set(data.shots.map((s) => key(s.weapon)))) await addGun(g);
    })();
  }

  private addZone(z: PovMatch["zones"][number]): void {
    const r = z.size / 100;
    const mesh = z.kind === "smoke"
      ? new THREE.Mesh(this.smoke, SMOKE)
      : new THREE.Mesh(this.wall, WALL);
    mesh.scale.setScalar(z.kind === "smoke" ? r : 1);
    if (z.kind === "wall") mesh.scale.x = r;
    const [x, y, depth] = toMap(z.pos);
    mesh.position.set(x, z.kind === "wall" ? y + WALL_M.height / 2 : y, depth);
    mesh.rotation.y = wallTurn(z.yaw);
    mesh.visible = false;
    this.scene.add(mesh);
    this.zones.push({ mesh, from: z.from, to: z.to });
  }

  round(t: number): PovMatch["rounds"][number] {
    const rounds = this.data?.rounds ?? [];
    return rounds.findLast((r) => r.start <= t) ?? (rounds[0] as PovMatch["rounds"][number]);
  }

  private alive(guid: string, round: { start: number }, t: number): boolean {
    return !this.data?.damage.some((d) => d.kill && d.to === guid && d.t >= round.start && d.t <= t);
  }

  resize(width: number, height: number): void {
    this.renderer.setSize(Math.round(width), Math.round(height), false);
  }

  /** Draws the match at `t` and says what the HUD has to show. `mark`: the moment being watched. */
  draw(t: number, mark: PovMark | null, frozen: boolean, width: number, height: number): HudState | null {
    const { data, motion } = this;
    if (!data || !motion) return null;
    const round = this.round(t);
    const dead = !this.alive(data.me, round, t);
    const died = dead ? (data.damage.find((d) => d.kill && d.to === data.me && d.t >= round.start)?.t ?? t) : t;
    const eye = motion.poseAt(data.me, t) ?? motion.poseAt(data.me, died - 20);
    if (!eye) return null;
    const { camera } = this;
    const turn = cameraTurn(eye.yaw, eye.pitch);
    const camPos: Vec3 = [eye.pos[0], eye.pos[1], eye.pos[2] + data.eyeZ - (dead ? 45 : 0)];
    camera.position.set(...toMap(camPos));
    camera.rotation.set(turn.x, turn.y, dead ? 0.25 : 0);

    for (const z of this.zones) z.mesh.visible = t >= z.from && t < z.to;
    for (const [guid, b] of this.bodies) {
      const p = this.alive(guid, round, t) ? motion.poseAt(guid, t) : null;
      b.root.visible = !!p;
      if (!p) continue;
      const [x, y, z] = toMap(p.pos);
      b.root.position.set(x, y - ORIGIN_M, z);
      b.root.rotation.y = Math.PI - (p.yaw * Math.PI) / 180;
      const mv = moved(motion, guid, t, p);
      b.agent?.pose(motionFor(mv.speed, mv.rel, (n) => !!(data.rig as Rig).motions[n]), t);
    }
    this.renderer.render(this.scene, camera);
    if (!dead) {
      const since = data.shots.findLast((s) => s.t <= t)?.t ?? -Infinity;
      const walk = Math.min(1, moved(motion, data.me, t, eye).speed / 5);
      this.hands.get(key(gunAt(data.shots, round, t)))?.draw(this.renderer, t, (t - since) / 1000, walk);
    }

    const foe = frozen && mark ? motion.poseAt(mark.enemy, t) : null;
    const ray = foe && { t, eye: camPos, aimDir: aimDir(eye.yaw, eye.pitch), enemyHead: [foe.pos[0], foe.pos[1], foe.pos[2] + data.headZ] as Vec3 };
    const project = (p: Vec3) => {
      const v = new THREE.Vector3(...toMap(p)).project(camera);
      return { x: ((v.x + 1) / 2) * width, y: ((1 - v.y) / 2) * height, front: v.z < 1 };
    };
    const recent = (ms: number) => data.damage.filter((d) => d.t <= t && t - d.t < ms);
    const hit = recent(250).findLast((d) => d.from === data.me);
    return {
      dead,
      hurt: recent(350).some((d) => d.to === data.me),
      hit: hit ? (hit.kill ? "kill" : "damage") : null,
      head: ray ? { ...project(ray.enemyHead), ...rayError(ray) } : null,
      frozen,
      enemy: mark?.enemyAgent ?? "Enemy",
      debuff: dead ? null : (data.debuffs.find((d) => t >= d.from && t <= d.to) ?? null),
      t,
    };
  }
}
