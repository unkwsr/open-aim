import { readFileSync, writeFileSync, mkdirSync, existsSync } from "node:fs";
import { join, dirname } from "node:path";
import { pathToFileURL } from "node:url";
import { spawnSync } from "node:child_process";

const [executable, fixture, project] = process.argv.slice(2);
const upstream = process.env.AIMVAL_UPSTREAM ?? join(project, ".upstream/open-aim");
const site = join(upstream, "app/site");
const stem = "viewmodel.fpgraph.f955f486d1";
const graph = join(site, "aim-ads", stem);
if (!existsSync(graph + ".json")) {
  console.log("Skipped fpgraph reference check because the pinned upstream assets are missing.");
  process.exit(77);
}
// en, x0, and wt sample packed tracks without the browser engine import.
const runtime = readFileSync(join(site, "aim-ads/graph-runtime.mjs"), "utf8");
const engineImport = /^import .*?BiMsX6Xn\.js';\r?$/gm;
if ([...runtime.matchAll(engineImport)].length !== 1) throw Error("Upstream import changed");
const lengthModule = pathToFileURL(join(site, "local/quaternion-length.mjs")).href;

// Adapts the quaternion operations used by Pt, without loading the browser engine.
class Quaternion {
  constructor(x = 0, y = 0, z = 0, w = 1) { this.set(x, y, z, w); }
  set(x, y, z, w) {
    Object.assign(this, { x, y, z, w });
    return this;
  }
  copy(q) { return this.set(q.x, q.y, q.z, q.w); }
  invert() { return this.set(-this.x, -this.y, -this.z, this.w); }
  normalize() {
    const n = Math.hypot(this.x, this.y, this.z, this.w) || 1;
    return this.set(this.x / n, this.y / n, this.z / n, this.w / n);
  }
  multiply(q) { return this.multiplyQuaternions(this, q); }
  multiplyQuaternions(a, b) {
    return this.set(
      a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
      a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
      a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
      a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
    );
  }
}

// Only the unused movement-lowering path reads the engine speed at module load.
const source = runtime.replace(engineImport,
  Quaternion.toString() + "\nconst o = Quaternion, n = 0, "
  + "m = {base:{maxSpeed:1},state:[{maxSpeed:1}]};")
  .replace("'/local/quaternion-length.mjs'", JSON.stringify(lengthModule))
  + "\nexport { en, x0, wt, Ft, Pt, tn };\n//# sourceURL=aimval-graph-runtime.mjs";
const { en, x0, wt, Ft, Pt, tn } = await import("data:text/javascript;base64,"
  + Buffer.from(source).toString("base64")).catch(error => {
  throw Error("Could not load upstream pose samplers: " + error.message);
});
const manifest = JSON.parse(readFileSync(graph + ".json", "utf8"));
const blob = Uint8Array.from(readFileSync(graph + ".bin")).buffer;
const rig = JSON.parse(readFileSync(join(site, "aim-viewmodel/default-vandal.json"), "utf8"))
  .arms.skeleton;
const index = new Map(rig.names.map((name, i) => [name, i]));
const count = rig.names.length;
const pack = { manifest, blob };
const sample = (name, time) => {
  const pose = new Ft(count);
  if (name) en(pack, name, index, count).sample(time, pose);
  return pose;
};
const aim = (space, x, y) => {
  const spec = manifest.blendSpaces[space];
  const weights = [];
  const size = x0(spec, x, y, weights);
  const pose = new Ft(count);
  wt(pose, weights.map(w => sample(spec.samples[w.index], 0)),
    weights.map(w => w.weight), size);
  return pose;
};
function serialize(pose) {
  return rig.names.map((_, i) => [
    ...pose.t.slice(i * 3, i * 3 + 3),
    ...pose.q.slice(i * 4, i * 4 + 4),
    ...pose.s.slice(i * 3, i * 3 + 3).map(s => 1 + s),
  ]);
}
function apply(pose, weight) {
  const bones = rig.names.map((_, i) => ({
    position: { x: rig.t[i * 3], y: rig.t[i * 3 + 1], z: rig.t[i * 3 + 2] },
    quaternion: new Quaternion(...rig.q.slice(i * 4, i * 4 + 4)).normalize(),
    scale: { x: 1, y: 1, z: 1 },
  }));
  Pt(bones, rig.parents, pose, weight, tn(count));
  return bones.map(({ position: p, quaternion: q, scale: s }) =>
    [p.x, p.y, p.z, q.x, q.y, q.z, q.w, s.x, s.y, s.z]);
}
const cases = [
  ...[0, .037, .247, .316, 1].map(time => ({ name: manifest.fire, time })),
  ...[.012, .351, 1.471].map(time => ({ name: manifest.slots.hip.walkAdd, time })),
  ...[[24, -32], [-73, 40], [89, 0], [0, 0]].map(input => ({
    space: "aimPrimaryAlt", input,
  })),
];
for (const test of cases) {
  const pose = test.space ? aim(test.space, ...test.input) : sample(test.name, test.time);
  test.bones = serialize(pose);
  test.weight = test.space ? 1 : .67;
  test.localPose = apply(pose, test.weight);
}
mkdirSync(dirname(fixture), { recursive: true });
writeFileSync(fixture, JSON.stringify({ graph, cases }), "utf8");
const run = spawnSync(executable, ["--test-case=fpgraph matches upstream bone transforms"], {
  stdio: "inherit",
  env: { ...process.env, AIMVAL_FPGRAPH_FIXTURE: fixture },
});
if (run.error) throw run.error;
process.exitCode = run.status ?? 1;
