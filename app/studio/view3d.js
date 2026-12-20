// The Studio's 3D view: the same drill as the 2D map, seen in 3D with an orbit camera.
// It only draws and answers "what is under the mouse"; editing stays in studio.js, which
// passes in everything it needs (drill, selection, helpers) and handles the results.
import * as THREE from "./vendor/three.module.js";
import { arenaBlocks, surfaceFor, darkArena, targetColor, arenaColor } from './arena.js';
import { dimensions, wallDepth } from './transform.js';
import { aimApplySurface, aimSurfaceSpec } from '/_assets/r20261021-1/next/js/CnrSARj_.js';
import { updateCrateOcclusion } from '/local/studio-crate-occlusion.mjs';
import { loadDetailedMap } from './detailed-map.js';
import { agentModel, agentModelNow } from './agent-models.js';
import { isDot, dotRadius, dotHeight, dotColor, hunterMarks } from './drill.js';

const RED = 0xe0646f, RED_SHOOT = 0xff4655, GREEN = 0x4ade80, ORANGE = 0xffb547, TEAL = 0x2fe0c8, AIR = 0x7fd8ff, SPOT = 0xb98cff;
const rad = (d) => (d * Math.PI) / 180;

export function createView3D(container, { redraw = () => {} } = {}) {
  const canvas = document.createElement("canvas");
  canvas.className = "view3d";
  const labels = document.createElement("canvas");
  labels.className = "labels3d";
  const status = document.createElement("div");
  status.className = "view3d-status";
  status.hidden = true;
  container.prepend(canvas, labels, status); // under the buttons and hints over the map
  const renderer = new THREE.WebGLRenderer({ canvas, antialias: true });
  renderer.setClearColor(0x07090c);
  const scene = new THREE.Scene();
  const editorFog = new THREE.Fog(0x07090c, 80, 220);
  scene.fog = editorFog;
  const camera = new THREE.PerspectiveCamera(50, 1, 0.1, 1000);
  scene.add(new THREE.HemisphereLight(0xdfe6ee, 0x20242c, 1.6));
  const sun = new THREE.DirectionalLight(0xffffff, 1.4);
  sun.position.set(30, 60, 20);
  scene.add(sun);

  const world = new THREE.Group(); // ground or map
  const things = new THREE.Group(); // drill items, rebuilt on change
  const detail = new THREE.Group(); // the real map in the Detailed view, owned by detailed-map.js
  scene.add(world, detail, things);

  const orbit = { target: new THREE.Vector3(), dist: 30, yaw: 0, pitch: rad(50) };
  let W = 1, H = 1, key = "", worldKey = "";
  // The detailed map this view shows. The map is shared between views (detailed-map.js caches
  // it), so the view on screen takes it back when it draws.
  let shownMap = null;
  // Detailed view: bots show the game's character model instead of the red pill.
  let showModels = false;
  // Map box, pillar and ledge tops: clicked onto (never drawn) so things can go on top of them.
  let tops = null;
  const HIDDEN = new THREE.MeshBasicMaterial({ colorWrite: false, depthWrite: false });
  HIDDEN.userData.studioShared = true;
  const pickables = []; // meshes with userData.hit
  const surfaces = []; // meshes you can place things on
  let bots = new Map(); // id -> { group, y } for the preview
  let flashes = []; // { id, curve, target, ball, burst }
  let labelList = []; // { text, pos, strong }
  let translationKey = '', translatedItem = null;
  const materialCache = new Map(), geometryCache = new Map();
  function sharedMaterial(key, make) {
    if (!materialCache.has(key)) {
      const material = make(); material.userData.studioShared = true;
      materialCache.set(key, material);
    }
    return materialCache.get(key);
  }
  function sharedGeometry(key, make) {
    if (!geometryCache.has(key)) {
      const geometry = make(); geometry.userData.studioShared = true;
      geometryCache.set(key, geometry);
    }
    return geometryCache.get(key);
  }
  function pruneMaterials() {
    const used = new Set();
    for (const group of [world, things]) group.traverse(o => {
      if (o.material) (Array.isArray(o.material) ? o.material : [o.material]).forEach(m => used.add(m));
    });
    for (const [key, material] of materialCache) if (!used.has(material)) { material.dispose(); materialCache.delete(key); }
  }
  // Translation keeps existing geometry, materials and GPU programs alive.
  // Geometry/settings changes still use the complete rebuild below.
  function moveSelected(drill, sel, h, previewing) {
    const item = drill.items.find(it => it.id === sel);
    if (previewing || !item || !['wall', 'block', 'smoke'].includes(item.kind)) { // smoke-drag-v1: smokes too
      translationKey = ''; translatedItem = null; return false;
    }
    const dependencies = item.kind === 'block' ? [drill.start, ...drill.items.filter(it => it !== item), ...drill.items.flatMap(it => it.route || [])].map(it => h.floorAt(it.x, it.z, it.y, it.kind === 'block' ? it.id : undefined) ?? it.y ?? 0) : [];
    const signature = JSON.stringify({ ...drill, items: drill.items.map(it => it === item ? { ...it, x: 0, y: 0, z: 0 } : it), dependencies }) + '|' + sel;
    const y = h.floorAt(item.x, item.z, item.y, item.kind === 'block' ? item.id : undefined) ?? item.y ?? 0;
    const previous = translatedItem;
    translatedItem = { x: item.x, y, z: item.z };
    if (signature !== translationKey || !previous) { translationKey = signature; return false; }
    const dx = item.x - previous.x, dy = y - previous.y, dz = item.z - previous.z;
    const block = item.kind === 'block' ? h.gameBlock(item, item.id, y) : null;
    for (const object of things.children) {
      if (object.userData.ownerId !== sel && object.userData.hit?.id !== sel && object.userData.moveWith !== sel) continue;
      if (object.userData.ownerId === sel) {
        const position = block?.position || { x: item.x, y: y + item.height / 2, z: item.z };
        object.position.set(position.x, position.y, position.z); object.updateMatrixWorld(true);
        continue;
      }
      object.position.x += dx; object.position.y += dy; object.position.z += dz;
      const origin = object.userData.hit?.origin;
      if (origin) { origin.x += dx; origin.y += dy; origin.z += dz; }
      if (object.userData.hit?.action === 'rotate') object.userData.hit.planeY += dy;
      object.updateMatrixWorld(true);
    }
    for (const label of labelList) if (label.moveWith === sel) label.pos.set(label.pos.x + dx, label.pos.y + dy, label.pos.z + dz); else if (label.ownerId === sel) label.pos.set(item.x, block ? block.position.y + item.h / 2 + .4 : y + item.height + .4, item.z);
    return true;
  }

  function resize() {
    const r = container.getBoundingClientRect();
    W = Math.max(1, r.width); H = Math.max(1, r.height);
    renderer.setPixelRatio(window.devicePixelRatio || 1);
    renderer.setSize(W, H, false);
    labels.width = Math.round(W * (window.devicePixelRatio || 1));
    labels.height = Math.round(H * (window.devicePixelRatio || 1));
    camera.aspect = W / H;
    camera.updateProjectionMatrix();
  }

  function placeCamera() {
    const { target, dist, yaw, pitch } = orbit;
    camera.position.set(
      target.x + Math.sin(yaw) * Math.cos(pitch) * dist,
      target.y + Math.sin(pitch) * dist,
      target.z + Math.cos(yaw) * Math.cos(pitch) * dist,
    );
    camera.lookAt(target);
  }

  // ---------- world: training range floor or the map's collision as a blockout ----------
  function setWorld(map, rangeSize, drill, detailed = false) {
    const k = map ? `map:${map.id}:${drill.arenaTheme}:${detailed}` : [rangeSize, drill.arenaWallHeight, drill.arenaTheme, drill.floorSurface, drill.wallSurface, drill.floorTileScale, drill.wallTileScale, JSON.stringify(drill.arenaColors || null)].join('|');
    if (k === worldKey) return;
    worldKey = k;
    detail.clear();
    shownMap = null;
    if (showModels !== !!(map && detailed)) { showModels = !!(map && detailed); key = ""; }
    if (tops) { tops.geometry.dispose(); tops = null; }
    if (map && map.topTris && map.topTris.length) {
      const g = new THREE.BufferGeometry();
      g.setAttribute("position", new THREE.BufferAttribute(map.topTris, 3));
      g.computeBoundingSphere();
      tops = new THREE.Mesh(g, new THREE.MeshBasicMaterial({ side: THREE.DoubleSide }));
      tops.updateMatrixWorld(true);
    }
    // The game's map shaders expect the game's own fog; the editor fog would black them out.
    scene.fog = map && detailed ? null : editorFog;
    status.hidden = true;
    const backdrop = map ? 0x07090c : new THREE.Color(arenaColor(drill, 'sky')).getHex();
    renderer.setClearColor(backdrop); editorFog.color.setHex(backdrop);
    disposeGroup(world);
    surfaces.length = 0;
    if (!map) {
      for (const block of arenaBlocks(drill)) {
        const material = surfaceMaterial(block);
        if (block.id !== 'ground') { material.transparent = true; material.opacity = .3; material.depthWrite = false; }
        const mesh = new THREE.Mesh(new THREE.BoxGeometry(block.size.x, block.size.y, block.size.z), material);
        mesh.position.set(block.position.x, block.position.y, block.position.z);
        mesh.userData.surface = true; mesh.userData.aimHit = true;
        world.add(mesh); if (block.id === 'ground') surfaces.push(mesh);
      }
      return;
    }
    const tri = (list, color, lift, seeThrough) => {
      const g = new THREE.BufferGeometry();
      const arr = new Float32Array(list.length);
      for (let i = 0; i < list.length; i += 3) { arr[i] = list[i]; arr[i + 1] = list[i + 1] + lift; arr[i + 2] = list[i + 2]; }
      g.setAttribute("position", new THREE.BufferAttribute(arr, 3));
      g.computeVertexNormals();
      const m = new THREE.Mesh(g, new THREE.MeshStandardMaterial({ color, roughness: 1, side: THREE.DoubleSide, flatShading: true, ...(seeThrough ? { transparent: true, opacity: 0.35, depthWrite: false } : {}) }));
      m.userData.aimHit = true; // walls/floors a Yoru flash can be aimed at (hitPoint)
      world.add(m);
      return m;
    };
    // Walls and roofs see-through, so your bots and start stay visible behind them.
    if (map.meshes.solid.length) tri(map.meshes.solid, 0x6b7280, 0, !!map.meshes.nav);
    if (map.meshes.nav) surfaces.push(tri(map.meshes.nav, 0x8d96a3, -0.05));
    else surfaces.push(world.children[0]);
    if (!detailed) return;
    // Detailed: the 3D floor stays on screen until the real map is fully ready (shaders
    // compiled, textures on the GPU), then it hides and only serves picking and placing.
    const live = () => worldKey === k;
    const step = (text) => { status.textContent = text; status.hidden = false; };
    step("Loading detailed map…");
    loadDetailedMap(map).then(async (group) => {
      if (!live()) return;
      step("Preparing shaders…");
      try { await compileShaders(group, live); } catch (error) { console.warn("Detailed map shaders:", error); }
      if (!live()) return;
      step("Uploading map to the GPU…");
      if (!(await warmUp(group, live))) { if (group.parent === detail) detail.remove(group); return; }
      shownMap = group;
      for (const m of world.children) m.material.visible = false;
      status.hidden = true;
      redraw();
    }).catch((error) => {
      console.warn("Detailed map:", error);
      if (!live()) return;
      status.textContent = "Detailed map unavailable. Showing the 3D floor.";
      redraw();
    });
  }

  // Shader programs are created a few meshes per frame; the driver then finishes them in
  // parallel, and compileAsync waits for that without blocking the page.
  async function compileShaders(group, live) {
    let start = performance.now();
    for (const mesh of group.children) {
      if (!live()) return;
      renderer.compile(mesh, camera, scene);
      if (performance.now() - start > 8) { await new Promise(requestAnimationFrame); start = performance.now(); }
    }
    if (live()) await renderer.compileAsync(group, camera, scene);
  }

  // Each piece is drawn once into a hidden 1x1 target, a few per frame, so its geometry and
  // textures reach the GPU before the map is shown and its first frame does not stall.
  // The target uses the screen's color space so the shaders match the ones the screen uses.
  async function warmUp(group, live) {
    const target = new THREE.WebGLRenderTarget(1, 1);
    target.texture.colorSpace = renderer.outputColorSpace;
    const meshes = [...group.children];
    for (const m of meshes) m.visible = false;
    detail.add(group);
    let start = performance.now();
    try {
      for (const m of meshes) {
        if (!live()) return false;
        const culled = m.frustumCulled;
        m.visible = true; m.frustumCulled = false;
        renderer.setRenderTarget(target);
        renderer.render(scene, camera);
        renderer.setRenderTarget(null);
        m.visible = false; m.frustumCulled = culled;
        if (performance.now() - start > 8) { await new Promise(requestAnimationFrame); start = performance.now(); }
      }
    } finally {
      renderer.setRenderTarget(null);
      target.dispose();
      for (const m of meshes) m.visible = true;
    }
    return live();
  }

  function disposeGroup(g) {
    for (const o of [...g.children]) {
      o.traverse((c) => { if (c.geometry && !c.geometry.userData.studioShared) c.geometry.dispose(); if (c.material) (Array.isArray(c.material) ? c.material : [c.material]).forEach((m) => { if (!m.userData.studioShared) m.dispose(); }); });
      g.remove(o);
    }
  }

  const mat = (color, extra = {}) => sharedMaterial('standard:' + JSON.stringify([color, extra]), () => new THREE.MeshStandardMaterial({ color, roughness: 0.8, ...extra }));
  function surfaceMaterial(spec, extra = {}) {
    return sharedMaterial('surface:' + JSON.stringify([spec, extra]), () => {
      const material = new THREE.MeshStandardMaterial({ color: spec.color, roughness: .8, ...extra });
      if (spec.surface) aimApplySurface(material, aimSurfaceSpec(spec.color, { pattern: spec.surface, seam: spec.surfaceSeam, scale: spec.surfaceScale, simple: spec.surfaceStyle === 'squares', industrial: spec.surfaceStyle?.startsWith('industrial'), industrialGrid: spec.surfaceStyle === 'industrial-grid', crate: spec.surfaceStyle?.startsWith('crates'), crateFloor: spec.surfaceStyle === 'crates-floor', crateWall: spec.surfaceStyle === 'crates-wall' }));
      return material;
    });
  }
  const glow = (color, opacity = 0.35) => sharedMaterial(`glow:${color}:${opacity}`, () => new THREE.MeshBasicMaterial({ color, transparent: true, opacity, depthWrite: false, side: THREE.DoubleSide }));
  function pickable(mesh, hit) { mesh.userData.hit = hit; pickables.push(mesh); return mesh; }
  function handle(x, y, z, color, hit, size = 0.25) {
    const m = pickable(new THREE.Mesh(sharedGeometry('handle:' + size, () => new THREE.SphereGeometry(size, 16, 12)), sharedMaterial('handle:' + color, () => new THREE.MeshBasicMaterial({ color, depthTest: false }))), hit);
    m.position.set(x, y, z);
    m.renderOrder = 10;
    things.add(m);
    return m;
  }
  // studio-arrow-handles: a resize handle is an arrow (shaft + head) pointing the way it grows the thing.
  // Both meshes answer the same hit; the group carries it too, so moveSelected() shifts its origin.
  const ARROW_SHAFT = () => new THREE.CylinderGeometry(.055, .055, .5, 8).translate(0, .25, 0);
  const ARROW_HEAD = () => new THREE.ConeGeometry(.19, .42, 14).translate(0, .71, 0);
  function arrowHandle(x, y, z, dir, color, hit, scale = 1, centered = false) {
    const material = sharedMaterial('arrow:' + color, () => new THREE.MeshBasicMaterial({ color, depthTest: false, depthWrite: false }));
    const group = new THREE.Group();
    group.add(pickable(new THREE.Mesh(sharedGeometry('arrow-shaft', ARROW_SHAFT), material), hit));
    group.add(pickable(new THREE.Mesh(sharedGeometry('arrow-head', ARROW_HEAD), material), hit));
    for (const m of group.children) { m.renderOrder = 10; if (centered) m.position.y = -.46; } // centered: the middle sits on (x, y, z)
    group.userData.hit = hit;
    group.userData.arrow = scale; // render() scales it with the camera distance
    group.position.set(x, y, z);
    group.scale.setScalar(scale);
    group.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), new THREE.Vector3(dir.x, dir.y || 0, dir.z).normalize());
    things.add(group);
    return group;
  }
  // An arrow centered on an end point (handles whose drag puts the end where the mouse is).
  function endArrow(p, y, dir, color, hit) {
    const l = Math.hypot(dir.x, dir.z) || 1, ux = dir.x / l, uz = dir.z / l;
    return arrowHandle(p.x, y, p.z, { x: ux, y: 0, z: uz }, color, hit, 1, true);
  }
  function resizeHandles(it, base) {
    const dims = dimensions(it), a = rad(it.turn || 0);
    const point = (x, y, z) => ({ x: it.x + Math.cos(a) * x + Math.sin(a) * z, y, z: it.z - Math.sin(a) * x + Math.cos(a) * z });
    const u = { x: Math.cos(a), y: 0, z: -Math.sin(a) }, v = { x: Math.sin(a), y: 0, z: Math.cos(a) };
    const add = (pos, dimension, axis, sign) => {
      const dir = { x: axis.x * sign, y: axis.y * sign, z: axis.z * sign };
      arrowHandle(pos.x, pos.y, pos.z, dir, 0xffffff, { type: 'transform', id: it.id, action: 'resize', dimension, sign, origin: pos, axis: dir });
    };
    // Arrows on both sides of each axis: pull either face (the opposite one stays). Wall length keeps
    // its end arrows (wallEnd), which also turn the wall.
    for (const s of [-1, 1]) {
      if (it.kind !== 'wall') add(point(s * (dims.w / 2 + .05), base + dims.h / 2, 0), 'w', u, s);
      if (it.shape !== 'pillar' && !(it.kind === 'block' && (it.shape === 'paint' || it.shape === 'arrow') && (it.wall === true || ['circle', 'ring'].includes(it.paintShape)))) add(point(0, base + dims.h / 2, s * (dims.d / 2 + .05)), 'd', v, s);
    }
    if (!(it.kind === 'block' && (it.shape === 'paint' || it.shape === 'arrow'))) add(point(0, base + dims.h + .05, 0), 'h', { x: 0, y: 1, z: 0 }, 1);
    rotationArrow(it, base, dims, point);
  }
  function rotationArrow(it, base, dims, point) {
    const radius = dims.d / 2 + 1.1, y = base + .2;
    const angle = .5, points = [];
    for (let i = 0; i <= 20; i++) {
      const t = -angle + angle * 2 * i / 20;
      const p = point(Math.sin(t) * radius, y, Math.cos(t) * radius);
      points.push(new THREE.Vector3(p.x, p.y, p.z));
    }
    const hit = { type: 'transform', id: it.id, action: 'rotate', planeY: y };
    const material = sharedMaterial('rotation-line', () => new THREE.LineBasicMaterial({ color: 0xffffff, depthTest: false, depthWrite: false }));
    const center = new THREE.Vector3(it.x, y, it.z);
    const line = pickable(new THREE.Line(new THREE.BufferGeometry().setFromPoints(points.map(p => p.clone().sub(center))), material), { ...hit });
    line.position.copy(center);
    line.renderOrder = 10; things.add(line);
    const end = points.at(-1), tangent = end.clone().sub(points.at(-2)).normalize();
    const mesh = pickable(new THREE.Mesh(sharedGeometry('rotation-arrow', () => new THREE.ConeGeometry(.24, .65, 10)), sharedMaterial('rotation-head', () => new THREE.MeshBasicMaterial({ color: 0xffffff, depthTest: false, depthWrite: false }))), { ...hit, origin: { x: end.x, y: end.y, z: end.z } });
    mesh.position.copy(end); mesh.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), tangent);
    mesh.renderOrder = 10; things.add(mesh);
  }
  function polyline(points, color, dashed = false) {
    const g = new THREE.BufferGeometry().setFromPoints(points.map((p) => new THREE.Vector3(p.x, p.y, p.z)));
    const m = dashed ? new THREE.LineDashedMaterial({ color, dashSize: 0.4, gapSize: 0.3 }) : new THREE.LineBasicMaterial({ color });
    const l = new THREE.Line(g, m);
    if (dashed) l.computeLineDistances();
    things.add(l);
    return l;
  }
  // The game's ramp: rises toward local +z.
  function wedge(hx, hy, hz) {
    const v = [[-hx, -hy, -hz], [hx, -hy, -hz], [hx, -hy, hz], [-hx, -hy, hz], [-hx, hy, hz], [hx, hy, hz]];
    const f = [[0, 1, 2], [0, 2, 3], [3, 2, 5], [3, 5, 4], [0, 4, 5], [0, 5, 1], [1, 5, 2], [0, 3, 4]];
    const arr = new Float32Array(f.flatMap((t) => t.flatMap((i) => v[i])));
    const g = new THREE.BufferGeometry();
    g.setAttribute("position", new THREE.BufferAttribute(arr, 3));
    g.computeVertexNormals();
    return g;
  }

  // A game block (from gameBlock()) split into the game's own parts.
  function addBlock(block, parts, material, hit, noSurface = false) {
    const group = new THREE.Group();
    group.position.set(block.position.x, block.position.y, block.position.z);
    group.rotation.y = block.rotationY || 0;
    for (const p of parts) {
      const geo = p.shape === "ramp" ? sharedGeometry('ramp', () => wedge(.5, .5, .5))
        : p.shape === "cylinder" ? sharedGeometry('cylinder', () => new THREE.CylinderGeometry(.5, .5, 1, 20))
        : sharedGeometry('box', () => new THREE.BoxGeometry(1, 1, 1));
      const m = new THREE.Mesh(geo, material);
      m.scale.set(p.half.x * 2, p.half.y * 2, p.half.z * 2);
      m.position.set(p.center.x, p.center.y, p.center.z);
      if (p.rotY) m.rotation.y = p.rotY; // floor-marks-v1: arrow head pieces
      if (hit) { pickable(m, hit); if (!noSurface) { m.userData.surface = true; surfaces.push(m); } }
      group.add(m);
    }
    things.add(group);
    group.userData.ownerId = hit?.id;
    return group;
  }

  function addBot(it, y, selected, h, drill) {
    const g = new THREE.Group();
    if (isDot(it)) {
      // dot-bots-v1: the ball at its height over a thin stand line; the group stays on the floor like a bot.
      const r = dotRadius(it), up = dotHeight(it);
      const ball = pickable(new THREE.Mesh(sharedGeometry('dot-ball:' + r, () => new THREE.SphereGeometry(r, 20, 14)), new THREE.MeshBasicMaterial({ color: new THREE.Color(dotColor(drill, it)) })), { type: "item", id: it.id });
      ball.position.y = up;
      // An invisible bigger ball so a small dot is still easy to click and drag.
      const grab = pickable(new THREE.Mesh(sharedGeometry('dot-grab', () => new THREE.SphereGeometry(0.45, 12, 8)), HIDDEN), { type: "item", id: it.id });
      grab.position.y = up;
      // dot-bots-v3: just the ball (no stand or floor ring); selected: a soft white shell around it.
      g.add(ball, grab);
      if (selected) { const shell = new THREE.Mesh(sharedGeometry('dot-shell:' + r, () => new THREE.SphereGeometry(r + 0.08, 20, 14)), glow(0xffffff, 0.3)); shell.position.y = up; g.add(shell); }
      // dot-bots-v4: white arrows above (higher) and below (lower) the ball; drag them to set its height.
      if (selected) for (const sign of [1, -1]) {
        const at = { x: it.x, y: y + up + sign * (r + 0.25), z: it.z };
        arrowHandle(at.x, at.y, at.z, { x: 0, y: sign, z: 0 }, 0xffffff, { type: 'transform', id: it.id, action: 'resize', dimension: 'height', sign, origin: at, axis: { x: 0, y: sign, z: 0 } }, 1);
      }
      g.position.set(it.x, y, it.z);
      things.add(g);
      bots.set(it.id, { group: g, y, item: it });
      labelList.push({ text: h.label(it), pos: new THREE.Vector3(it.x, y + up + r + 0.35, it.z), strong: selected, follow: it.id });
      return;
    }
    const tall = it.crouch ? 1.15 : 1.75;
    const bodyMat = mat(it.shoots !== "off" ? RED_SHOOT : RED, { emissive: selected ? 0x553333 : 0x000000 });
    const body = pickable(new THREE.Mesh(new THREE.CapsuleGeometry(0.3, tall - 0.6, 4, 12), bodyMat), { type: "item", id: it.id });
    body.position.y = tall / 2;
    const nose = new THREE.Mesh(new THREE.BoxGeometry(0.16, 0.12, 0.3), mat(0xffffff));
    nose.position.set(0, tall - 0.25, -0.32);
    g.add(body, nose);
    if (it.shoots !== "off") {
      const ring = new THREE.Mesh(new THREE.TorusGeometry(0.45, 0.05, 8, 24), new THREE.MeshBasicMaterial({ color: ORANGE }));
      ring.rotation.x = Math.PI / 2; ring.position.y = 0.05; g.add(ring);
    }
    if (selected) {
      const ring = new THREE.Mesh(new THREE.TorusGeometry(0.6, 0.04, 8, 32), new THREE.MeshBasicMaterial({ color: 0xffffff }));
      ring.rotation.x = Math.PI / 2; ring.position.y = 0.04; g.add(ring);
    }
    g.position.set(it.x, y, it.z);
    g.rotation.y = rad(h.facingOf(it));
    things.add(g);
    const entry = { group: g, y, item: it, body, nose, tall, mesh: null, low: it.crouch && it.move !== "copycat" };
    bots.set(it.id, entry);
    if (showModels) {
      const wear = (model) => {
        entry.mesh = new THREE.Mesh(model.geometry, model.material);
        g.add(entry.mesh);
        if (it.move === "copycat") entry.low = undefined; // copycatPose picks the pose on the next frame
        // The pill stays as the invisible thing you click and drag.
        body.material = HIDDEN; nose.visible = false;
      };
      // studio-placement: a model that is already loaded goes on at once. Waiting for the promise showed the
      // red pill for one frame after every rebuild, so a bot flickered pill/model all the way through a drag.
      const crouched = it.crouch && it.move !== "copycat", ready = agentModelNow(it.look, crouched);
      if (ready) wear(ready);
      else if (ready === undefined) agentModel(it.look, crouched).then((model) => {
        if (!model || g.parent !== things) return; // no model for this look, or redrawn since
        wear(model);
        redraw();
      });
    }
    labelList.push({ text: h.label(it), pos: new THREE.Vector3(it.x, y + tall + 0.35, it.z), strong: selected, follow: it.id });
  }

  // ---------- rebuild everything from the drill ----------
  // h: helpers from studio.js (floorAt, plan, flashTarget, gameBlock, blockParts, label, facingOf, across, wallEnds, startDir)
  function sync(drill, sel, h, previewing) {
    const k = JSON.stringify(drill) + "|" + sel + "|" + previewing + "|" + (h.groupKey ? h.groupKey() : "");
    if (k === key) return;
    key = k;
    if (moveSelected(drill, sel, h, previewing)) return;
    disposeGroup(things);
    pickables.length = 0;
    for (let i = surfaces.length - 1; i >= 0; i--) if (!world.children.includes(surfaces[i])) surfaces.splice(i, 1);
    bots = new Map(); flashes = []; labelList = [];
    const Y = (x, z, y) => h.floorAt(x, z, y) ?? y ?? 0;

    // structures and walls
    for (const it of drill.items) {
      const isSel = it.id === sel;
      if (it.kind === "block" && h.isMark(it)) {
        // floor-marks-v1: flat Paint / Arrow; not a surface to stand things on.
        const block = h.gameBlock(it, it.id, Y(it.x, it.z, it.y));
        addBlock(block, h.markParts(it), surfaceMaterial({ color: h.markColor(it) }, { emissive: isSel ? 0x333333 : 0x000000 }), { type: "item", id: it.id }, true);
        if (isSel && !previewing && it.shape !== 'holddot') resizeHandles(it, block.position.y - block.size.y / 2);
        labelList.push({ ownerId: it.id, text: h.label(it), pos: new THREE.Vector3(it.x, block.position.y + block.size.y / 2 + 0.4, it.z), strong: isSel });
      } else if (it.kind === "block") {
        const block = h.gameBlock(it, it.id, Y(it.x, it.z, it.y));
        const m = it.invisible ? glow(AIR, isSel ? 0.35 : 0.18) : surfaceMaterial(surfaceFor(drill, it, it.shape === 'floor'), { emissive: isSel ? 0x333333 : 0x000000 }); // studio-air-floor
        addBlock(block, h.blockParts(block), m, { type: "item", id: it.id });
        if (isSel && !previewing) resizeHandles(it, block.position.y - it.h / 2);
        labelList.push({ ownerId: it.id, text: h.label(it), pos: new THREE.Vector3(it.x, block.position.y + it.h / 2 + 0.4, it.z), strong: isSel });
      } else if (it.kind === "wall") {
        const y = Y(it.x, it.z, it.y);
        const block = { position: { x: it.x, y: y + it.height / 2, z: it.z }, rotationY: rad(it.turn || 0) };
        const m = it.invisible ? glow(AIR, isSel ? 0.35 : 0.18) : surfaceMaterial(surfaceFor(drill, it), { emissive: isSel ? 0x222222 : 0x000000 });
        addBlock(block, [{ shape: "box", center: { x: 0, y: 0, z: 0 }, half: { x: it.length / 2, y: it.height / 2, z: wallDepth(it) / 2 } }], m, { type: "item", id: it.id });
        if (isSel && !previewing) {
          for (const [i, p] of h.wallEnds(it).entries()) endArrow(p, y + .25, { x: p.x - it.x, z: p.z - it.z }, 0xffffff, { type: 'wallEnd', id: it.id, end: i }); // studio-arrow-handles
          resizeHandles(it, y);
        }
        labelList.push({ ownerId: it.id, text: h.label(it), pos: new THREE.Vector3(it.x, y + it.height + 0.4, it.z), strong: isSel });
      } else if (it.kind === "smoke") {
        // The ball (or Cypher Cage cylinder) the game blocks sight with: floor + height + the agent's lift.
        const y = Y(it.x, it.z, it.y), spec = h.smokeSpec(it), lift = it.height || 0, cy = y + lift + spec.lift, n0 = things.children.length;
        const isCy = !!spec.cylinder;
        const topY = isCy ? cy + (spec.height || 2.9) : cy + spec.radius;
        const color = isCy ? 0x38e8ff : 0xa974ff;
        const geo = isCy
          ? sharedGeometry(`cage:${spec.radius}:${spec.height || 2.9}`, () => new THREE.CylinderGeometry(spec.radius, spec.radius, spec.height || 2.9, 32, 1, true))
          : sharedGeometry('smoke:' + spec.radius, () => new THREE.SphereGeometry(spec.radius, 24, 16));
        const s = pickable(new THREE.Mesh(geo, glow(color, isSel ? 0.32 : 0.2, true)), { type: "item", id: it.id });
        s.position.set(it.x, isCy ? cy + (spec.height || 2.9) / 2 : cy, it.z);
        things.add(s);
        if (isCy) {
          const ring = new THREE.Mesh(sharedGeometry(`cage-ring:${spec.radius}`, () => new THREE.RingGeometry(spec.radius - 0.12, spec.radius, 32)), new THREE.MeshBasicMaterial({ color: 0x8ef5ff, side: THREE.DoubleSide }));
          ring.rotation.x = -Math.PI / 2;
          ring.position.set(it.x, cy + 0.02, it.z);
          things.add(ring);
        }
        if (lift > 0) polyline([{ x: it.x, y: y + 0.02, z: it.z }, { x: it.x, y: isCy ? cy : cy - spec.radius, z: it.z }], color, true);
        // Height: a white dot on top, dragged straight up or down.
        if (isSel) arrowHandle(it.x, topY + 0.2, it.z, { x: 0, y: 1, z: 0 }, 0xffffff, { type: 'transform', id: it.id, action: 'resize', dimension: 'height', sign: 1, origin: { x: it.x, y: topY + 0.2, z: it.z }, axis: { x: 0, y: 1, z: 0 } }, 1.2);
        labelList.push({ moveWith: it.id, text: h.label(it) + (lift ? ` · ${lift.toFixed(1)} m up` : ""), pos: new THREE.Vector3(it.x, topY + 0.7, it.z), strong: isSel });
        for (let i = n0; i < things.children.length; i++) things.children[i].userData.moveWith = it.id; // smoke-drag-v1: moved as one while dragging
      } else if (it.kind === "targets") {
        const y = Y(it.x, it.z, it.y) + (it.lift ?? 1.6);
        const zone = pickable(new THREE.Mesh(new THREE.PlaneGeometry(Math.max(0.6, it.width), Math.max(0.6, it.height)), glow(new THREE.Color(targetColor(drill)).getHex(), isSel ? 0.3 : 0.15)), { type: "item", id: it.id });
        zone.position.set(it.x, y, it.z);
        zone.rotation.y = rad(h.facingOf(it));
        things.add(zone);
        const a = h.across(it), n = Math.max(1, Math.min(it.count, 6));
        for (let i = 0; i < n; i++) {
          const f = n === 1 ? 0 : i / (n - 1) - 0.5;
          const ball = new THREE.Mesh(new THREE.SphereGeometry({ small: 0.12, medium: 0.2, large: 0.32 }[it.size] || 0.2, 16, 12), new THREE.MeshBasicMaterial({ color: new THREE.Color(targetColor(drill)) }));
          ball.position.set(it.x + a.x * f * it.width, y, it.z + a.z * f * it.width);
          things.add(ball);
        }
        if (isSel) for (const s of [-1, 1]) endArrow({ x: it.x + a.x * s * it.width / 2, z: it.z + a.z * s * it.width / 2 }, y, { x: a.x * s, z: a.z * s }, 0xffffff, { type: "width", id: it.id });
        labelList.push({ text: h.label(it), pos: new THREE.Vector3(it.x, y + it.height / 2 + 0.4, it.z), strong: isSel });
      }
    }

    // Things selected together: a white ring on the floor around each one.
    if (h.inGroup) for (const it of drill.items) {
      if (!h.inGroup(it.id)) continue;
      const m = it.kind === "bot" ? 0.7 : it.kind === "smoke" ? 4.6 : it.kind === "wall" ? (it.length || 4) / 2 : it.kind === "targets" ? (it.width || 6) / 2 : Math.max(it.w || 1, it.d || 1) / 2 + 0.3;
      const rr = Math.round(m * 10) / 10;
      const ring = new THREE.Mesh(sharedGeometry('group-ring:' + rr, () => new THREE.RingGeometry(rr, rr + 0.12, 48).rotateX(-Math.PI / 2)), glow(0xffffff, 0.9));
      ring.position.set(it.x, Y(it.x, it.z, it.y) + 0.06, it.z); ring.renderOrder = 9; things.add(ring);
    }
    // bots, their routes, strafe lines and flashes
    for (const it of drill.items.filter((i) => i.kind === "bot")) {
      const isSel = it.id === sel;
      const y = Y(it.x, it.z, it.y);
      // waves-tabs-v1: a bot of another wave than the one being edited: a faint see-through body, still clickable.
      if (h.faded && h.faded(it)) {
        const ghost = pickable(new THREE.Mesh(sharedGeometry('spot-body', () => new THREE.CylinderGeometry(0.3, 0.3, 1.75, 16).translate(0, 0.875, 0)), glow(0xb8c0c8, 0.12)), { type: "item", id: it.id });
        ghost.position.set(it.x, y, it.z); things.add(ghost);
        continue;
      }
      if (it.route) {
        const pts = it.route.map((p) => ({ x: p.x, y: Y(p.x, p.z, p.y) + 0.08, z: p.z }));
        polyline(it.move === "patrol" && pts.length > 2 ? [...pts, pts[0]] : pts, isSel ? ORANGE : 0x8a6a3a, true);
        if (isSel) pts.forEach((p, i) => handle(p.x, p.y + 0.15, p.z, i === 0 ? GREEN : i === pts.length - 1 && it.move !== "patrol" ? RED_SHOOT : ORANGE, { type: "point", id: it.id, index: i }, 0.3));
      }
      // Extra random spots: a purple ring and see-through body where it can show up, its route dashed.
      // Drag the ring/body (or point 1) to move the whole spot; points 2+ move on their own.
      if (Array.isArray(it.spots)) it.spots.forEach((s, j) => {
        const sy = Y(s.x, s.z, s.y), move = { type: "spotMove", id: it.id, spot: j, index: s.route ? 0 : -1 };
        if (isDot(it)) {
          // dot-spots-v1: a dot's spot is a see-through purple ball at its own height (on its wall if it has one).
          const r = dotRadius(it), up = Number.isFinite(s.dotHeight) ? s.dotHeight : dotHeight(it);
          const ball = pickable(new THREE.Mesh(new THREE.SphereGeometry(Math.max(r, 0.12), 20, 14), glow(SPOT, isSel ? 0.55 : 0.3)), move);
          ball.position.set(s.x, sy + up, s.z); things.add(ball);
          const grab = pickable(new THREE.Mesh(new THREE.SphereGeometry(0.45, 10, 8), new THREE.MeshBasicMaterial({ visible: false })), move);
          grab.position.copy(ball.position); things.add(grab);
          // dot-spots-v2: white up / down arrows on each spot of the selected dot: drag to set that spot's height.
          if (isSel) for (const sign of [1, -1]) {
            const at = { x: s.x, y: sy + up + sign * (r + 0.25), z: s.z };
            arrowHandle(at.x, at.y, at.z, { x: 0, y: sign, z: 0 }, 0xffffff, { type: 'transform', id: it.id, action: 'resize', dimension: 'height', sign, spot: j, origin: at, axis: { x: 0, y: sign, z: 0 } }, 1);
          }
          return;
        }
        const ring =pickable(new THREE.Mesh(sharedGeometry('spot-ring', () => new THREE.RingGeometry(0.45, 0.62, 32).rotateX(-Math.PI / 2)), glow(SPOT, isSel ? 0.85 : 0.45)), move);
        ring.position.set(s.x, sy + 0.05, s.z); things.add(ring);
        const ghost = pickable(new THREE.Mesh(sharedGeometry('spot-body', () => new THREE.CylinderGeometry(0.3, 0.3, 1.75, 16).translate(0, 0.875, 0)), glow(SPOT, isSel ? 0.22 : 0.1)), move);
        ghost.position.set(s.x, sy, s.z); things.add(ghost);
        if (s.route) {
          const pts = s.route.map((p) => ({ x: p.x, y: Y(p.x, p.z, p.y) + 0.08, z: p.z }));
          polyline(it.move === "patrol" && pts.length > 2 ? [...pts, pts[0]] : pts, SPOT, true);
          if (isSel) pts.forEach((p, i) => handle(p.x, p.y + 0.15, p.z, SPOT, i === 0 ? move : { type: "spotPoint", id: it.id, spot: j, index: i }, 0.28));
        } else if (isSel) handle(s.x, sy + 0.15, s.z, SPOT, move, 0.28);
        // A peeker's A-D strafe at this spot's peek point; drag an end for this spot's own width.
        if (it.move === "peek" && it.peekStrafe && s.route && s.route[1]) {
          const sp = s.route[1], a = h.across(it, sp), half = h.spotPeekWidth(it, s) / 2, py = Y(sp.x, sp.z, sp.y);
          polyline([{ x: sp.x - a.x * half, y: py + 0.1, z: sp.z - a.z * half }, { x: sp.x + a.x * half, y: py + 0.1, z: sp.z + a.z * half }], SPOT, it.peekStrafe === "random");
          if (isSel) for (const k of [-1, 1]) endArrow({ x: sp.x + a.x * half * k, z: sp.z + a.z * half * k }, py + 0.15, { x: a.x * k, z: a.z * k }, ORANGE, { type: "spotPeekWidth", id: it.id, spot: j });
        }
      });
      const hp = h.hunterPaths ? h.hunterPaths(it) : null; // hunter-route-v1
      if (hp) for (const p of hp) {
        polyline(p.pts.map((q) => ({ x: q.x, y: Y(q.x, q.z, it.y) + 0.1, z: q.z })), isSel ? ORANGE : 0x8a6a3a, true);
        if (p.stop) { const dot = new THREE.Mesh(sharedGeometry('hunter-stop', () => new THREE.SphereGeometry(0.22, 14, 10)), new THREE.MeshBasicMaterial({ color: RED_SHOOT })); dot.position.set(p.stop.x, Y(p.stop.x, p.stop.z, it.y) + 0.25, p.stop.z); things.add(dot); }
      }
      const run = h.runFrames(it);
      if (run) {
        const pts = [];
        for (let i = 0; i < run.length; i += 6) pts.push({ x: run[i], y: run[i + 1] + 0.08, z: run[i + 2] });
        polyline(pts, isSel ? ORANGE : 0x8a6a3a);
      }
      if (it.move === "strafe") {
        const a = h.across(it), half = it.width / 2, y = isDot(it) ? Y(it.x, it.z, it.y) + dotHeight(it) : Y(it.x, it.z, it.y);
        polyline([{ x: it.x - a.x * half, y: y + 0.08, z: it.z - a.z * half }, { x: it.x + a.x * half, y: y + 0.08, z: it.z + a.z * half }], isSel ? ORANGE : 0x8a6a3a);
        if (isSel) for (const s of [-1, 1]) endArrow({ x: it.x + a.x * half * s, z: it.z + a.z * half * s }, y + 0.15, { x: a.x * s, z: a.z * s }, ORANGE, { type: "width", id: it.id });
      }
      // A peeker's A-D strafe at its peek spot (point 2); drag an end to set how wide.
      if (it.move === "peek" && it.peekStrafe && it.route && it.route[1]) {
        const sp = it.route[1], a = h.across(it, sp), half = h.peekWidth(it) / 2, sy = Y(sp.x, sp.z, sp.y);
        polyline([{ x: sp.x - a.x * half, y: sy + 0.1, z: sp.z - a.z * half }, { x: sp.x + a.x * half, y: sy + 0.1, z: sp.z + a.z * half }], isSel ? ORANGE : 0x8a6a3a, it.peekStrafe === "random");
        if (isSel) for (const s of [-1, 1]) endArrow({ x: sp.x + a.x * half * s, z: sp.z + a.z * half * s }, sy + 0.15, { x: a.x * s, z: a.z * s }, ORANGE, { type: "peekWidth", id: it.id });
      }
      if (isSel && h.fixedFacing(it) && !isDot(it)) {
        // peek-facing-v2: a peeker's turn handle sits at its peek spot (point 2), where its direction matters.
        const f = h.dir(h.facingOf(it)), o = h.turnFrom(it), oy = o === it ? y : Y(o.x, o.z, o.y);
        handle(o.x + f.x * 2.2, oy + 1.5, o.z + f.z * 2.2, 0xffffff, { type: "botTurn", id: it.id });
      }
      const fl = h.flashPath(it);
      if (fl) {
        const pts = [];
        // fl.flight: the agent's own flight (Reyna straight with its reach, KAY/O lob, others curve).
        for (let i = 0; i <= 24; i++) {
          if (fl.flight) { const q = fl.flight.point(i / 24); pts.push({ x: q.x, y: q.y, z: q.z }); continue; }
          const q = fl.curve(i / 24); pts.push({ x: q.x, y: fl.fromY + 1.5 + (fl.toY - fl.fromY - 1.5) * (i / 24) + Math.sin((Math.PI * i) / 24) * 0.8, z: q.z });
        }
        polyline(pts, 0xffffff, true);
        if (fl.flight && fl.flight.short) polyline([fl.flight.at, { x: fl.target.x, y: fl.toY, z: fl.target.z }], 0xff4655, true);
        const star = handle(fl.target.x, fl.toY, fl.target.z, 0xffffff, { type: "flash", id: it.id }, 0.28);
        star.geometry = sharedGeometry('flash-star', () => new THREE.OctahedronGeometry(0.3));
        const ball = new THREE.Mesh(new THREE.SphereGeometry(0.15, 12, 8), new THREE.MeshBasicMaterial({ color: 0xffffff }));
        const burst = new THREE.Mesh(new THREE.SphereGeometry(1, 20, 14), new THREE.MeshBasicMaterial({ color: 0xffffff, transparent: true, opacity: 0, depthWrite: false }));
        ball.visible = false; burst.visible = false;
        things.add(ball, burst);
        const pop = fl.flight ? fl.flight.at : { x: fl.target.x, y: fl.toY, z: fl.target.z };
        flashes.push({ id: it.id, pts, ball, burst, at: new THREE.Vector3(pop.x, pop.y, pop.z), fly: fl.flight?.fly, glow: fl.flight?.glow });
      }
      addBot(it, y, isSel, h, drill);
    }

    // you
    const st = drill.start, sy = Y(st.x, st.z, st.y);
    const you = new THREE.Group();
    const body = pickable(new THREE.Mesh(new THREE.CapsuleGeometry(0.32, 1.1, 4, 12), mat(GREEN, { emissive: sel === "start" ? 0x225533 : 0 })), { type: "start" });
    body.position.y = 0.87;
    you.add(body);
    you.position.set(st.x, sy, st.z);
    things.add(you);
    const d = h.dir(st.facing);
    polyline([{ x: st.x, y: sy + 1.6, z: st.z }, { x: st.x + d.x * 4, y: sy + 1.6, z: st.z + d.z * 4 }], GREEN);
    handle(st.x + d.x * 4, sy + 1.6, st.z + d.z * 4, GREEN, { type: "turn" });
    labelList.push({ text: "YOU", pos: new THREE.Vector3(st.x, sy + 2.2, st.z), strong: sel === "start", you: true });
    // hunter-marks-v1: the selected Hunter's stop ring / peek line around your start (dashed orange on the floor).
    const hm = hunterMarks(drill.items.find((i) => i.id === sel), drill);
    if (hm) {
      let pts;
      if (hm.kind === "ring") { pts = []; for (let i = 0; i <= 96; i++) { const t = (i / 96) * Math.PI * 2, x = hm.center.x + Math.cos(t) * hm.r, z = hm.center.z + Math.sin(t) * hm.r; pts.push({ x, y: Y(x, z, st.y) + 0.12, z }); } }
      else { pts = []; for (let i = 0; i <= 24; i++) { const x = hm.a.x + (hm.b.x - hm.a.x) * i / 24, z = hm.a.z + (hm.b.z - hm.a.z) * i / 24; pts.push({ x, y: Y(x, z, st.y) + 0.12, z }); } }
      const l = polyline(pts, ORANGE, true);
      l.material.depthTest = false; l.renderOrder = 8;
      const lp = hm.kind === "ring" ? { x: hm.center.x + h.dir(st.facing).x * hm.r, z: hm.center.z + h.dir(st.facing).z * hm.r } : hm.center;
      labelList.push({ text: hm.label, pos: new THREE.Vector3(lp.x, Y(lp.x, lp.z, st.y) + 0.6, lp.z), strong: true });
    }
    // Extra places you can start (one is picked each round): see-through green bodies with where they look.
    if (Array.isArray(st.spots)) st.spots.forEach((s, j) => {
      const y2 = Y(s.x, s.z, s.y), f = h.dir(s.facing ?? st.facing);
      const ghost = pickable(new THREE.Mesh(sharedGeometry('start-ghost', () => new THREE.CapsuleGeometry(0.32, 1.1, 4, 12).translate(0, 0.87, 0)), glow(GREEN, sel === "start" ? 0.45 : 0.25)), { type: "startSpot", index: j });
      ghost.position.set(s.x, y2, s.z); things.add(ghost);
      polyline([{ x: s.x, y: y2 + 1.6, z: s.z }, { x: s.x + f.x * 4, y: y2 + 1.6, z: s.z + f.z * 4 }], GREEN, true);
      if (sel === "start") handle(s.x + f.x * 4, y2 + 1.6, s.z + f.z * 4, GREEN, { type: "startSpotTurn", index: j });
      labelList.push({ text: `START ${j + 2}`, pos: new THREE.Vector3(s.x, y2 + 2.2, s.z), strong: sel === "start" });
    });
    pruneMaterials();
  }

  // copycat-pose-v1 (19 Nov 2026): a copycat crouches in the preview when its recording does, like it
  // does in the game: the crouching model (or a shorter pill) while the run's crouch is past half.
  // Jumps already show as height; the Studio has only the standing and crouching models, no jump clip.
  function copycatPose(b, crouch) {
    if ((b.item.move !== "copycat" && b.item.move !== "hunter") || !b.body) return; // rush-pose-v1: Hunters crouch too
    const low = (crouch ?? 0) > 0.5;
    if (low === b.low) return;
    b.low = low;
    const k = low ? 1.15 / b.tall : 1;
    b.body.scale.y = k; b.body.position.y = (b.tall * k) / 2; b.nose.position.y = b.tall * k - 0.25;
    if (!b.mesh) return;
    const ready = agentModelNow(b.item.look, low);
    if (ready) { b.mesh.geometry = ready.geometry; b.mesh.material = ready.material; }
    else if (ready === undefined) agentModel(b.item.look, low).then(() => { b.low = !low; redraw(); }); // swaps once loaded
  }

  // ---------- preview: move bots and flashes ----------
  function animate(t, h) {
    for (const [id, b] of bots) {
      const at = h.previewPos(b.item, t);
      copycatPose(b, at.crouch);
      b.group.visible = at.shown;
      // A copycat's height comes from its recording (jumps), others stand on the floor.
      b.group.position.set(at.x, (at.y ?? h.floorAt(at.x, at.z, b.y) ?? b.y) + (at.lift || 0), at.z); // lift: a Hunter's jump
      const lab = labelList.find((l) => l.follow === id);
      if (lab) lab.pos.set(at.x, b.group.position.y + (isDot(b.item) ? dotHeight(b.item) + dotRadius(b.item) + 0.35 : 2.1), at.z);
      const fl = flashes.find((f) => f.id === id);
      if (fl) {
        const age = at.flashAge, fly = fl.fly ?? h.FUSE, glow = fl.glow ?? 0.6;
        fl.ball.visible = age !== undefined && age < fly;
        fl.burst.visible = age !== undefined && age >= fly && age < fly + glow;
        if (fl.ball.visible) { const p = fl.pts[Math.min(fl.pts.length - 1, Math.floor((age / fly) * (fl.pts.length - 1)))]; fl.ball.position.set(p.x, p.y, p.z); }
        if (fl.burst.visible) { const k = (age - fly) / glow; fl.burst.position.copy(fl.at); fl.burst.scale.setScalar(0.5 + k * 4); fl.burst.material.opacity = 0.9 * (1 - k); }
      }
    }
  }
  function still(h) {
    for (const b of bots.values()) {
      const at = h.stillPos(b.item);
      copycatPose(b, at ? at.crouch : 0);
      b.group.visible = true;
      b.group.position.set(at ? at.x : b.item.x, at ? at.y : b.y, at ? at.z : b.item.z);
    }
    for (const f of flashes) { f.ball.visible = false; f.burst.visible = false; }
    for (const l of labelList) if (l.follow) { const b = bots.get(l.follow); if (b) l.pos.set(b.group.position.x, b.group.position.y + (isDot(b.item) ? dotHeight(b.item) + dotRadius(b.item) + 0.35 : b.item.crouch ? 1.5 : 2.1), b.group.position.z); }
  }

  function render() {
    if (shownMap && shownMap.parent !== detail) detail.add(shownMap);
    placeCamera();
    updateCrateOcclusion(scene, camera);
    // studio-arrow-handles: arrows keep about the same size on screen (never smaller than 1 m).
    for (const o of things.children) if (o.userData.arrow) { const s = Math.max(1, camera.position.distanceTo(o.position) * .045) * o.userData.arrow; if (o.scale.x !== s) { o.scale.setScalar(s); o.updateMatrixWorld(true); } }
    renderer.render(scene, camera);
    const g = labels.getContext("2d");
    const dpr = window.devicePixelRatio || 1;
    g.setTransform(dpr, 0, 0, dpr, 0, 0);
    g.clearRect(0, 0, W, H);
    g.font = "700 12px Bahnschrift, Segoe UI";
    g.textAlign = "center";
    const v = new THREE.Vector3();
    for (const l of labelList) {
      v.copy(l.pos).project(camera);
      if (v.z > 1) continue;
      const x = (v.x + 1) / 2 * W, y = (1 - v.y) / 2 * H;
      const w = g.measureText(l.text).width + 10;
      g.fillStyle = l.you ? "rgba(74,222,128,.95)" : l.strong ? "rgba(255,255,255,.95)" : "rgba(10,17,24,.8)";
      g.fillRect(x - w / 2, y - 13, w, 17);
      g.fillStyle = l.you || l.strong ? "#0a1118" : "#e6e9ec";
      g.fillText(l.text, x, y);
    }
  }

  // ---------- mouse helpers ----------
  const ray = new THREE.Raycaster();
  ray.params.Line.threshold = .12;
  const ndc = (px, py) => new THREE.Vector2((px / W) * 2 - 1, -(py / H) * 2 + 1);
  function pick(px, py) {
    ray.setFromCamera(ndc(px, py), camera);
    // Handles first (drawn on top), then the nearest thing.
    const hits = ray.intersectObjects(pickables, false);
    const top = hits.find((x) => x.object.renderOrder === 10) || hits[0];
    return top ? top.object.userData.hit : null;
  }
  // studio-placement: the point of the real (Detailed) map under the mouse, read from the graphics card:
  // the map is drawn into a 3x3 pixel picture around the mouse with a material that writes how far away
  // each pixel is and which way its surface faces. So a click lands on exactly what you see: walls and
  // roofs block it, invisible collision does not, and anything visible under a roof can be reached.
  const pickTarget = new THREE.WebGLRenderTarget(3, 3, { type: THREE.FloatType, format: THREE.RGBAFormat, minFilter: THREE.NearestFilter, magFilter: THREE.NearestFilter, depthBuffer: true });
  const pickMaterials = new Map(), pickPixel = new Float32Array(4), clearWas = new THREE.Color();
  let pickBroken = false;
  function pickMaterial(source) {
    const side = source.side ?? THREE.FrontSide, shown = source.visible !== false;
    const k = side + "|" + shown;
    if (!pickMaterials.has(k)) pickMaterials.set(k, new THREE.ShaderMaterial({
      side, visible: shown, fog: false, toneMapped: false,
      vertexShader: `varying vec3 vWorld;
        void main() {
          vec4 p = vec4(position, 1.0);
          #ifdef USE_INSTANCING
            p = instanceMatrix * p;
          #endif
          vec4 w = modelMatrix * p;
          vWorld = w.xyz;
          gl_Position = projectionMatrix * viewMatrix * w;
        }`,
      fragmentShader: `varying vec3 vWorld;
        void main() {
          vec3 n = normalize(cross(dFdx(vWorld), dFdy(vWorld)));
          vec3 toEye = cameraPosition - vWorld;
          if (dot(n, toEye) < 0.0) n = -n;
          gl_FragColor = vec4(n, length(toEye));
        }`,
    }));
    return pickMaterials.get(k);
  }
  function mapPoint(px, py) {
    if (!shownMap || shownMap.parent !== detail || pickBroken) return null;
    placeCamera();
    camera.updateMatrixWorld(true);
    const meshes = shownMap.children, was = meshes.map((m) => m.material);
    const worldShown = world.visible, thingsShown = things.visible, alpha = renderer.getClearAlpha();
    renderer.getClearColor(clearWas);
    pickPixel.fill(0);
    try {
      for (const m of meshes) m.material = Array.isArray(m.material) ? m.material.map(pickMaterial) : pickMaterial(m.material);
      world.visible = things.visible = false;
      camera.setViewOffset(W, H, px - 1.5, py - 1.5, 3, 3);
      renderer.setRenderTarget(pickTarget);
      renderer.setClearColor(0x000000, 0);
      renderer.clear();
      renderer.render(scene, camera);
      renderer.readRenderTargetPixels(pickTarget, 1, 1, 1, 1, pickPixel);
    } catch (error) {
      console.warn("Studio map picking unavailable:", error);
      pickBroken = true;
    } finally {
      meshes.forEach((m, i) => { m.material = was[i]; });
      world.visible = worldShown; things.visible = thingsShown;
      camera.clearViewOffset();
      renderer.setRenderTarget(null);
      renderer.setClearColor(clearWas, alpha);
    }
    const far = pickPixel[3];
    if (!(far > 0) || !Number.isFinite(far)) return null;
    ray.setFromCamera(ndc(px, py), camera);
    const at = ray.ray.origin.clone().addScaledVector(ray.ray.direction, far);
    return { x: at.x, y: at.y, z: at.z, distance: far, normal: { x: pickPixel[0], y: pickPixel[1], z: pickPixel[2] }, seen: true, map: true };
  }
  const cpuHit = (hit) => {
    const n = hit.face ? hit.face.normal.clone().transformDirection(hit.object.matrixWorld) : new THREE.Vector3(0, 1, 0);
    if (n.dot(ray.ray.direction) > 0) n.negate();
    return { x: hit.point.x, y: hit.point.y, z: hit.point.z, distance: hit.distance, normal: { x: n.x, y: n.y, z: n.z }, seen: true };
  };
  // What is under the mouse to put things on: { x, y, z, normal (facing you), seen } (skipId: leave out a
  // structure being dragged). seen: the point is on something drawn (not a guess). Detailed view: the real
  // map as drawn, or a built structure in front of it. Other views: the floor, built structures and the
  // map's box/pillar/ledge tops. Nothing there: a point at height fallbackY, marked loose.
  // blind: skip the drawn map (what every view did before; kept for the placement check).
  function surfacePoint(px, py, skipId, fallbackY, blind = false) {
    const seenMap = blind ? null : mapPoint(px, py);
    ray.setFromCamera(ndc(px, py), camera);
    const built = surfaces.filter((m) => (m.userData.hit ? m.userData.hit.id !== skipId : !seenMap));
    const hit = ray.intersectObjects(tops && !seenMap ? [...built, tops] : built, false)[0];
    if (hit && (!seenMap || hit.distance < seenMap.distance)) return cpuHit(hit);
    if (seenMap) return seenMap;
    const loose = planePoint(px, py, fallbackY ?? orbit.target.y);
    return loose ? { ...loose, loose: true } : null;
  }
  // Where a world point is on screen (pixels, like the mouse) and how far from the camera, or null behind it.
  function screenPoint(x, y, z) {
    placeCamera();
    camera.updateMatrixWorld(true);
    const v = new THREE.Vector3(x, y, z).project(camera);
    return v.z > 1 || v.z < -1 ? null : { x: (v.x + 1) / 2 * W, y: (1 - v.y) / 2 * H, distance: camera.position.distanceTo(new THREE.Vector3(x, y, z)) };
  }
  // Any wall, floor, box or built piece under the mouse, with the way that surface faces (toward the camera side):
  // used to aim a bouncing flash exactly. null when nothing is under the mouse.
  function hitPoint(px, py) {
    ray.setFromCamera(ndc(px, py), camera);
    const list = [...world.children.filter((m) => m.isMesh && m.userData.aimHit), ...surfaces];
    const hit = ray.intersectObjects(list, false)[0];
    if (!hit) return null;
    const n = hit.face ? hit.face.normal.clone().transformDirection(hit.object.matrixWorld) : new THREE.Vector3(0, 1, 0);
    if (n.dot(ray.ray.direction) > 0) n.negate();
    return { x: hit.point.x, y: hit.point.y, z: hit.point.z, normal: { x: n.x, y: n.y, z: n.z } };
  }
  function planePoint(px, py, y) {
    ray.setFromCamera(ndc(px, py), camera);
    const p = new THREE.Vector3();
    const ok = ray.ray.intersectPlane(new THREE.Plane(new THREE.Vector3(0, 1, 0), -y), p);
    return ok ? { x: p.x, y, z: p.z } : null;
  }
  // Freeze a screen projection for the gesture so a moving handle cannot feed
  // back into its own drag. Works for vertical axes and rotated pieces too.
  function beginTransform(hit, px, py) {
    if (hit.action === 'rotate') {
      const start = planePoint(px, py, hit.planeY);
      return start ? { start, planeY: hit.planeY } : null;
    }
    const p = new THREE.Vector3(hit.origin.x, hit.origin.y, hit.origin.z);
    const q = p.clone().add(new THREE.Vector3(hit.axis.x, hit.axis.y, hit.axis.z));
    p.project(camera); q.project(camera);
    const sx = (q.x - p.x) * W / 2, sy = -(q.y - p.y) * H / 2;
    // Looking straight down an axis collapses its screen projection. In that
    // case, upward dragging expands it at the current camera distance.
    if (sx * sx + sy * sy < 1) {
      const distance = camera.position.distanceTo(new THREE.Vector3(hit.origin.x, hit.origin.y, hit.origin.z));
      return { px, py, sx: 0, sy: -H / (2 * Math.tan(rad(camera.fov) / 2) * Math.max(.1, distance)) };
    }
    return { px, py, sx, sy };
  }
  function transformDelta(gesture, px, py) {
    return ((px - gesture.px) * gesture.sx + (py - gesture.py) * gesture.sy) / (gesture.sx * gesture.sx + gesture.sy * gesture.sy);
  }
  function rotationDelta(gesture, item, px, py) {
    const at = planePoint(px, py, gesture.planeY);
    if (!at) return null;
    return (Math.atan2(at.x - item.x, at.z - item.z) - Math.atan2(gesture.start.x - item.x, gesture.start.z - item.z)) * 180 / Math.PI;
  }
  function orbitBy(dx, dy) {
    orbit.yaw -= dx * 0.006;
    orbit.pitch = Math.max(rad(8), Math.min(rad(88), orbit.pitch + dy * 0.006));
  }
  function panBy(dx, dy) {
    const s = orbit.dist * 0.0015;
    moveBy(dy * s, -dx * s);
  }
  // Moves the point you look at `forward` / `right` metres along the ground, as the camera faces.
  // Used by panning and by WASD.
  // Space / Ctrl: raises or lowers the point you look at (the camera goes with it).
  function moveUp(dy) { orbit.target.y = Math.max(-50, Math.min(300, orbit.target.y + dy)); }
  function moveBy(forward, right) {
    const sin = Math.sin(orbit.yaw), cos = Math.cos(orbit.yaw);
    orbit.target.x += -sin * forward + cos * right;
    orbit.target.z += -cos * forward - sin * right;
  }
  function zoomBy(f) { orbit.dist = Math.max(3, Math.min(400, orbit.dist / f)); }
  // Behind and above `start`, looking the way it looks.
  function frame(start, y, facing) {
    orbit.target.set(start.x, y, start.z);
    orbit.yaw = rad(facing);
    orbit.pitch = rad(40);
    orbit.dist = 26;
  }
  function focus(x, y, z) { orbit.target.set(x, y, z); }
  function dispose() {
    // A closed view must stop loading: the detailed map is shared, and a late finish here would
    // take it away from the view that replaced this one (that view then drew black).
    worldKey = "disposed";
    disposeGroup(things); disposeGroup(world);
    for (const material of materialCache.values()) material.dispose(); materialCache.clear();
    for (const geometry of geometryCache.values()) geometry.dispose(); geometryCache.clear();
    pickables.length = surfaces.length = 0; bots.clear(); flashes = []; labelList = [];
    detail.clear();
    pickTarget.dispose(); for (const material of pickMaterials.values()) material.dispose(); pickMaterials.clear();
    renderer.dispose(); canvas.remove(); labels.remove(); status.remove();
  }

  return { canvas, labels, status, resize, setWorld, sync, animate, still, render, pick, surfacePoint, mapPoint, screenPoint, hitPoint, planePoint, beginTransform, transformDelta, rotationDelta, orbitBy, panBy, moveBy, moveUp, zoomBy, frame, focus, dispose, forceRebuild: () => { key = ''; translationKey = ''; translatedItem = null; } };
}
