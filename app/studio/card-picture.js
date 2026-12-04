// publish-cover-v1 (2 Dec 2026): the Community Workshop card picture made when a drill is published.
// The real map (the same models as the Detailed view) or the drill's blocks, drawn in the cards' flat greys and cut
// at head height, with red bots, their routes and the white start arrow. Uploaded as the drill's cover, so every
// player just loads a picture. Camera and colours match app/workshop-3d-covers.js (the fallback for old drills).
import * as THREE from "./vendor/three.module.js";
import { loadMap } from "./map-data.js";
import { loadDetailedMap, forgetDetailedMap } from "./detailed-map.js";
export { forgetDetailedMap };

const W = 640, H = 360, SS = 2; // drawn at 2x, then scaled down (smooth edges)
const MAX_BYTES = 190000; // the workshop takes at most 200 KB

// Flat palette by surface: floors by height against the start, walls darker low and lighter high, cut tops light.
function paletteMaterial(clip, ref) {
  const m = new THREE.MeshBasicMaterial({ side: THREE.DoubleSide, clippingPlanes: clip });
  m.onBeforeCompile = (s) => {
    s.uniforms.uRef = { value: ref };
    s.vertexShader = "varying vec3 vW;\n" + s.vertexShader.replace("#include <project_vertex>",
      "#include <project_vertex>\n vec4 wq = vec4(transformed, 1.0);\n#ifdef USE_INSTANCING\n wq = instanceMatrix * wq;\n#endif\n vW = (modelMatrix * wq).xyz;");
    s.fragmentShader = "varying vec3 vW;\nuniform float uRef;\n" + s.fragmentShader.replace("vec4 diffuseColor = vec4( diffuse, opacity );", `
      vec3 nrm = normalize(cross(dFdx(vW), dFdy(vW)));
      float rel = vW.y - uRef;
      vec3 c;
      if (!gl_FrontFacing && abs(nrm.y) < 0.6) c = vec3(0.290, 0.310, 0.349); // inside of a cut wall: its top
      else if (abs(nrm.y) > 0.6) c = rel > 1.2 ? vec3(0.290, 0.310, 0.349) : rel < -1.2 ? vec3(0.086, 0.094, 0.114) : vec3(0.133, 0.149, 0.176);
      else {
        float lit = abs(nrm.x) > abs(nrm.z) ? 1.0 : 0.82;
        c = mix(vec3(0.106, 0.118, 0.141), vec3(0.227, 0.243, 0.278), smoothstep(-1.0, 2.0, rel)) * lit * 1.15;
      }
      vec4 diffuseColor = vec4(pow(c, vec3(2.2)), 1.0); // palette is in sRGB; the renderer outputs sRGB`);
  };
  m.customProgramCacheKey = () => "card-picture-palette";
  return m;
}

const fetchJson = (u) => fetch(u).then((r) => { if (!r.ok) throw new Error(`${u}: ${r.status}`); return r.json(); });

// The map's own models, re-wrapped with the palette (the Detailed view keeps the originals).
async function mapPieces(d, material) {
  const map = await loadMap(d.map, fetchJson);
  const group = await loadDetailedMap(map);
  const out = new THREE.Group();
  for (const o of group.children) {
    const mat = Array.isArray(o.material) ? o.material[0] : o.material;
    if (mat && (mat.transparent || mat.alphaTest > 0)) continue; // glass, foliage, decals
    const m = o.isInstancedMesh ? new THREE.InstancedMesh(o.geometry, material, o.count) : new THREE.Mesh(o.geometry, material);
    if (o.isInstancedMesh) m.instanceMatrix = o.instanceMatrix;
    m.matrixAutoUpdate = false; m.matrix.copy(o.matrix); m.matrixWorld.copy(o.matrixWorld); m.frustumCulled = false;
    out.add(m);
  }
  return { group: out, map };
}

// Target scenes: their blocks as boxes (the big flat one is the ground).
function blockPieces(d, material) {
  const out = new THREE.Group();
  for (const [px, py, pz, sx, sy, sz, r] of d.blocks || []) {
    const m = new THREE.Mesh(new THREE.BoxGeometry(Math.max(sx, 0.01), Math.max(sy, 0.01), Math.max(sz, 0.01)), material);
    m.position.set(px, py, pz); m.rotation.y = r; out.add(m);
  }
  return out;
}

function overlays(scene, d, routes) {
  const over = (m) => { m.depthTest = false; m.depthWrite = false; m.transparent = true; return m; };
  const routeMat = over(new THREE.MeshBasicMaterial({ color: 0xff4655, opacity: 0.6, side: THREE.DoubleSide }));
  const botMat = over(new THREE.MeshBasicMaterial({ color: 0xff4655 }));
  for (const route of routes) {
    const pos = [];
    for (let i = 0; i + 1 < route.length; i++) {
      const [x1, y1, z1] = route[i], [x2, y2, z2] = route[i + 1], L = Math.hypot(x2 - x1, z2 - z1) || 1, w = 0.22;
      const nx = (-(z2 - z1) / L) * w, nz = ((x2 - x1) / L) * w;
      pos.push(x1 + nx, y1 + 0.06, z1 + nz, x2 + nx, y2 + 0.06, z2 + nz, x2 - nx, y2 + 0.06, z2 - nz,
        x1 + nx, y1 + 0.06, z1 + nz, x2 - nx, y2 + 0.06, z2 - nz, x1 - nx, y1 + 0.06, z1 - nz);
    }
    const g = new THREE.BufferGeometry(); g.setAttribute("position", new THREE.Float32BufferAttribute(pos, 3));
    const line = new THREE.Mesh(g, routeMat); line.renderOrder = 1; scene.add(line);
    const end = route[route.length - 1], dot = new THREE.Mesh(new THREE.CircleGeometry(0.4, 16), routeMat);
    dot.rotation.x = -Math.PI / 2; dot.position.set(end[0], end[1] + 0.06, end[2]); dot.renderOrder = 1; scene.add(dot);
  }
  for (const [x, y, z] of d.bots) {
    const body = new THREE.Mesh(new THREE.CylinderGeometry(0.34, 0.34, 1.5, 12), botMat); body.position.set(x, y + 0.75, z); body.renderOrder = 2;
    const head = new THREE.Mesh(new THREE.SphereGeometry(0.3, 12, 8), botMat); head.position.set(x, y + 1.8, z); head.renderOrder = 2;
    scene.add(body, head);
  }
  const sp = d.spawn, arrow = new THREE.Shape();
  arrow.moveTo(0, 1); arrow.lineTo(0.75, -0.8); arrow.lineTo(0, -0.4); arrow.lineTo(-0.75, -0.8); arrow.closePath();
  const a = new THREE.Mesh(new THREE.ShapeGeometry(arrow), over(new THREE.MeshBasicMaterial({ color: 0xffffff, side: THREE.DoubleSide })));
  a.rotation.order = "YXZ"; a.rotation.set(-Math.PI / 2, sp[3], 0); a.scale.setScalar(0.7); a.position.set(sp[0], sp[1] + 0.08, sp[2]); a.renderOrder = 3;
  scene.add(a);
}

// Same camera as the cards: above and behind the start, aimed at the middle of the start and the bots.
function cardCamera(d) {
  const sp = d.spawn, pts = [[sp[0], sp[2]], ...d.bots.map((b) => [b[0], b[2]]), ...(d.routes || []).flat().map((q) => [q[0], q[2]])];
  let x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9;
  for (const [x, z] of pts) { x0 = Math.min(x0, x); x1 = Math.max(x1, x); z0 = Math.min(z0, z); z1 = Math.max(z1, z); }
  const C = [(x0 + x1) / 2, sp[1], (z0 + z1) / 2], R = Math.max(9, Math.hypot(x1 - x0, z1 - z0) / 2 + 5);
  const yaw = sp[3], pitch = d.map ? -0.62 : -0.5, half = (30 * Math.PI) / 180;
  const fx = -Math.sin(yaw), fz = -Math.cos(yaw), cp = Math.cos(pitch), spn = Math.sin(pitch);
  const cam = new THREE.PerspectiveCamera((2 * Math.atan(Math.tan(half) * H / W) * 180) / Math.PI, W / H, 0.2, 2000);
  // Same direction as the cards, but moved and pulled back until the start, every bot (feet and head) and every
  // route point fit inside the picture with a margin. The cards' fixed distance can leave the start off the bottom.
  const dir = new THREE.Vector3(fx * cp, spn, fz * cp), target = new THREE.Vector3(...C), v = new THREE.Vector3();
  const must = [[sp[0], sp[1], sp[2]], ...d.bots.flatMap((b) => [[b[0], b[1], b[2]], [b[0], b[1] + 2, b[2]]]), ...(d.routes || []).flat()];
  const tanH = Math.tan(half) * 0.9, tanV = Math.tan(half) * (H / W) * 0.86;
  const place = (dd) => { cam.position.copy(target).addScaledVector(dir, -dd); cam.lookAt(target); cam.updateMatrixWorld(true); };
  const bounds = () => {
    let ax = -1e9, bx = 1e9, ay = -1e9, by = 1e9, behind = false;
    for (const q of must) {
      v.set(q[0], q[1], q[2]).applyMatrix4(cam.matrixWorldInverse);
      if (v.z > -0.5) { behind = true; continue; }
      const x = v.x / -v.z, y = v.y / -v.z; ax = Math.max(ax, x); bx = Math.min(bx, x); ay = Math.max(ay, y); by = Math.min(by, y);
    }
    return { ax, bx, ay, by, behind };
  };
  const fits = (b) => !b.behind && b.ax - b.bx <= tanH * 2 && b.ay - b.by <= tanV * 2;
  let dist = (R / Math.tan(half)) * 1.05;
  for (let pass = 0; pass < 4; pass++) {
    let lo = 4, hi = 600;
    for (let i = 0; i < 30; i++) { const mid = (lo + hi) / 2; place(mid); if (fits(bounds())) hi = mid; else lo = mid; }
    dist = hi; place(dist);
    // shift the aim point so the points sit in the middle of the picture
    const b = bounds(), right = new THREE.Vector3().setFromMatrixColumn(cam.matrixWorld, 0), up = new THREE.Vector3().setFromMatrixColumn(cam.matrixWorld, 1);
    target.addScaledVector(right, ((b.ax + b.bx) / 2) * dist).addScaledVector(up, ((b.ay + b.by) / 2) * dist);
  }
  place(dist);
  return { cam, box: [x0, x1, z0, z1] };
}

// code: the drill's share code; version: the workshop version (keeps main.js's drill-3d file for online drills;
// your own Studio drills are always read fresh). Returns base64 JPEG (no "data:" prefix), a data URL and the map.
export async function makeCardPicture(code, version = 1) {
  const d = await fetchJson(`/api/local/drill-3d?code=${encodeURIComponent(code)}&v=${encodeURIComponent(version)}`);
  if (!d || !d.spawn || !d.bots) throw new Error("No drill data.");
  const ref = d.spawn[1], { cam, box } = cardCamera(d), MG = 7;
  const clip = d.map ? [new THREE.Plane(new THREE.Vector3(0, -1, 0), ref + 3.2),
    new THREE.Plane(new THREE.Vector3(1, 0, 0), -(box[0] - MG)), new THREE.Plane(new THREE.Vector3(-1, 0, 0), box[1] + MG),
    new THREE.Plane(new THREE.Vector3(0, 0, 1), -(box[2] - MG)), new THREE.Plane(new THREE.Vector3(0, 0, -1), box[3] + MG)]
    : [new THREE.Plane(new THREE.Vector3(0, -1, 0), 2.6)];
  const material = paletteMaterial(clip, ref);
  const scene = new THREE.Scene();
  let routes = (d.routes || []).filter((r) => r.length > 1);
  if (d.map) {
    const { group, map } = await mapPieces(d, material);
    scene.add(group);
    // route heights: the standing height nearest the start's
    const near = (x, z) => { const l = map.levelsAt(x, z) || []; let best = ref, gap = 1e9; for (const y of l) { const g = Math.abs(y - ref); if (g < gap && y - ref < 3 && ref - y < 6) { gap = g; best = y; } } return best; };
    routes = routes.map((r) => r.map(([x, , z]) => [x, near(x, z), z]));
  } else scene.add(blockPieces(d, material));
  overlays(scene, d, routes);

  const canvas = document.createElement("canvas");
  const renderer = new THREE.WebGLRenderer({ canvas, antialias: true, preserveDrawingBuffer: true });
  try {
    renderer.setPixelRatio(1); renderer.setSize(W * SS, H * SS, false); renderer.localClippingEnabled = true; renderer.setClearColor(0x0e1116);
    renderer.render(scene, cam);
    const out = document.createElement("canvas"); out.width = W; out.height = H;
    const ctx = out.getContext("2d"); ctx.imageSmoothingQuality = "high"; ctx.drawImage(canvas, 0, 0, W, H);
    let quality = 0.88, url = out.toDataURL("image/jpeg", quality);
    while (url.length * 0.75 > MAX_BYTES && quality > 0.4) { quality -= 0.12; url = out.toDataURL("image/jpeg", quality); }
    return { image: url.slice(url.indexOf(",") + 1), url, map: d.map };
  } finally {
    scene.traverse((o) => { if (o.geometry && !o.isInstancedMesh && !(d.map && o.material === material)) o.geometry.dispose(); });
    material.dispose(); renderer.dispose(); renderer.forceContextLoss();
  }
}

// A picture the creator picks instead: any size in, 640x360 JPEG out (cropped to fill).
export function pickOwnPicture() {
  return new Promise((resolve, reject) => {
    const input = document.createElement("input");
    input.type = "file"; input.accept = "image/jpeg,image/png,image/webp";
    input.onchange = () => {
      const file = input.files && input.files[0]; if (!file) { resolve(null); return; }
      const img = new Image(), src = URL.createObjectURL(file);
      img.onload = () => {
        const c = document.createElement("canvas"); c.width = W; c.height = H;
        const k = Math.max(W / img.width, H / img.height), w = img.width * k, h = img.height * k;
        c.getContext("2d").drawImage(img, (W - w) / 2, (H - h) / 2, w, h); URL.revokeObjectURL(src);
        let q = 0.88, url = c.toDataURL("image/jpeg", q);
        while (url.length * 0.75 > MAX_BYTES && q > 0.4) { q -= 0.12; url = c.toDataURL("image/jpeg", q); }
        resolve({ image: url.slice(url.indexOf(",") + 1), url });
      };
      img.onerror = () => { URL.revokeObjectURL(src); reject(new Error("That file could not be read as a picture.")); };
      img.src = src;
    };
    input.click();
  });
}
