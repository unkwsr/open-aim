// valorant-spray-v1: wall spray rebuilt from VALORANT's own spray files (exported 2026-12-04).
//   PlayerSprayComponent: SprayCooldownSeconds 5, MaxAllowedSprays 1.
//   FXC_Spray_Base: DecalComponent DecalSize 64/64/64 uu (half size -> 1.28 m), offset -32 uu,
//     unlit deferred decal (sprayReveal_Mat), "Reveal" timeline drives UpperLimit 2 -> 1 in 0.213 s,
//     PlayOnStart = Play_Items_SprayCan_Spray (spraycan_spray_01 + spraycan_rattle_01, 1.144 s total).
// The decal is projected onto the map triangles inside the box (it wraps over corners and props like
// an Unreal decal). The paint-in shader is a reconstruction: cooked materials do not ship their graph,
// so the sprayReveal mask (G = soft sprayed edge, R = streak noise) is used the way it looks meant.
// Spray range is native code (AresSpray) and not in the files; the old 4 m reach is kept.
// spray-fast-v1: map triangles are indexed once per geometry in chunks of 128 with bounding boxes, so a
// press only looks at the chunks near the crosshair (was every map triangle, twice: ~0.2-0.5 s per press).
export function createWallSpray(T, stage, getMap, isRunning) {
  const { cQ: BufferGeometry, dZ: Float32BufferAttribute, dp: MeshBasicMaterial, bd: Mesh, cN: Texture,
    be: Vector3, c_: Matrix4, bg: SRGBColorSpace } = T;
  const COOLDOWN_MS = 5000;           // SprayCooldownSeconds
  const SIZE = 1.28;                  // DecalSize 64 uu half extent, both axes
  const FRONT = .32, BACK = .96;      // 128 uu deep box, centre moved 32 uu
  const REVEAL_MS = 213.02032;        // Reveal curve: UpperLimit 2 -> 1
  const REACH = 4;
  const CHUNK = 128;
  const ART = { url: '/aim-sprays/snow-leopard.jpg', aspect: 194 / 259 };
  const up = new Vector3(0, 1, 0);
  const geometryIndex = new WeakMap();
  let current, material, artwork, mask, bitmaps = [], loading, revealStart = 0;
  let generation = 0, nextPlacement = 0, disposed = false;
  const uniforms = { uSprayMask: { value: null }, uSprayUpper: { value: 1 } };

  async function bitmapFrom(url) {
    const response = await fetch(url);
    if (!response.ok) throw Error('Missing spray file ' + url);
    const image = await createImageBitmap(await response.blob(), { imageOrientation: 'flipY' });
    bitmaps.push(image);
    const texture = new Texture(image);
    texture.flipY = false;
    texture.needsUpdate = true;
    return texture;
  }

  function loadArtwork() {
    loading ??= Promise.all([bitmapFrom(ART.url), bitmapFrom('/aim-sprays/spray-reveal.png')]).then(([art, reveal]) => {
      if (disposed) return;
      artwork = art;
      artwork.colorSpace = SRGBColorSpace;
      mask = reveal;
      uniforms.uSprayMask.value = mask;
      material = new MeshBasicMaterial({ map: artwork, transparent: true, depthWrite: false,
        polygonOffset: true, polygonOffsetFactor: -4, polygonOffsetUnits: -4 });
      material.onBeforeCompile = shader => {
        Object.assign(shader.uniforms, uniforms);
        shader.fragmentShader = 'uniform sampler2D uSprayMask;\nuniform float uSprayUpper;\n' +
          shader.fragmentShader.replace('#include <map_fragment>', `
#ifdef USE_MAP
  vec4 sprayArt = texture2D( map, vMapUv );
  vec3 sprayMask = texture2D( uSprayMask, vMapUv ).rgb;
  float sprayStreak = clamp( ( sprayMask.r - .33 ) / .22, 0., 1. );
  float sprayT = 2. - uSprayUpper;
  float sprayPaint = smoothstep( sprayStreak - .18, sprayStreak, sprayT * 1.18 );
  diffuseColor *= sprayArt;
  diffuseColor.a *= sprayMask.g * sprayPaint;
#endif`);
      };
      material.customProgramCacheKey = () => 'valorant-spray-v1';
    }).catch(error => {
      loading = null;
      console.warn('Wall spray:', error);
    });
    return loading;
  }
  loadArtwork(); // ready before the first press

  // Build the map index in the background as soon as a map is up, under 2 ms at a time so it never
  // shows up as a hitch, so the first press is as quick as the rest. A press before it finishes walks the map.
  let warmedMap = null, warmTimer = 0, pending = null;
  function warm() {
    warmTimer = 0;
    if (disposed) return;
    const map = getMap();
    if (map && map !== warmedMap) {
      warmedMap = map;
      grid = null;
      const todo = [];
      map.traverse(object => {
        if (!object.isMesh || object.isSkinnedMesh || !object.geometry?.attributes?.position) return;
        if (object.isInstancedMesh) for (let i = 0; i < object.count; i++) todo.push(object, i);
        else todo.push(object, -1);
      });
      pending = { map, todo, at: 0, cells: new Map(), big: [], stamp: 0 };
    }
    if (pending && pending.map !== map) pending = null;
    if (pending) {
      const until = performance.now() + 2, instance = new Matrix4(), world = new Matrix4(), centre = new Vector3();
      while (pending.at < pending.todo.length && performance.now() < until) {
        const object = pending.todo[pending.at], i = pending.todo[pending.at + 1];
        pending.at += 2;
        const geometry = object.geometry;
        indexOf(geometry);
        const matrixWorld = i < 0 ? object.matrixWorld : world.multiplyMatrices(object.matrixWorld, (object.getMatrixAt(i, instance), instance));
        centre.copy(geometry.boundingSphere.center).applyMatrix4(matrixWorld);
        const entry = { object, geometry, world: matrixWorld.clone(), x: centre.x, y: centre.y, z: centre.z,
          r: geometry.boundingSphere.radius * matrixWorld.getMaxScaleOnAxis(), seen: 0 };
        if (entry.r > 16) { pending.big.push(entry); continue; }
        for (let cx = Math.floor((entry.x - entry.r) / CELL); cx <= Math.floor((entry.x + entry.r) / CELL); cx++)
          for (let cz = Math.floor((entry.z - entry.r) / CELL); cz <= Math.floor((entry.z + entry.r) / CELL); cz++) {
            const key = cx * 65536 + cz;
            let list = pending.cells.get(key);
            if (!list) pending.cells.set(key, list = []);
            list.push(entry);
          }
      }
      if (pending.at >= pending.todo.length) { grid = pending; pending = null; }
    }
    warmTimer = setTimeout(warm, pending ? 16 : 250);
  }
  warmTimer = setTimeout(warm, 250);

  // One-time index per geometry: triangle vertex positions + a bounding box per chunk of 128 triangles.
  function indexOf(geometry) {
    let entry = geometryIndex.get(geometry);
    if (entry) return entry;
    const position = geometry.attributes.position, index = geometry.index;
    let P = position.array;
    if (position.isInterleavedBufferAttribute || !(P instanceof Float32Array) || position.itemSize !== 3 || position.normalized) {
      P = new Float32Array(position.count * 3);
      for (let i = 0; i < position.count; i++) {
        P[i * 3] = position.getX(i); P[i * 3 + 1] = position.getY(i); P[i * 3 + 2] = position.getZ(i);
      }
    }
    const I = index ? index.array : null;
    const tris = Math.floor((index ? index.count : position.count) / 3);
    const chunks = Math.ceil(tris / CHUNK), boxes = new Float32Array(chunks * 6);
    for (let c = 0; c < chunks; c++) {
      let x0 = Infinity, y0 = Infinity, z0 = Infinity, x1 = -Infinity, y1 = -Infinity, z1 = -Infinity;
      for (let t = c * CHUNK, end = Math.min(tris, t + CHUNK) * 3; t * 3 < end; t++) for (let k = 0; k < 3; k++) {
        const v = (I ? I[t * 3 + k] : t * 3 + k) * 3, x = P[v], y = P[v + 1], z = P[v + 2];
        if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; if (z < z0) z0 = z; if (z > z1) z1 = z;
      }
      boxes.set([x0, y0, z0, x1, y1, z1], c * 6);
    }
    geometry.boundingSphere || geometry.computeBoundingSphere();
    entry = { P, I, tris, boxes };
    geometryIndex.set(geometry, entry);
    return entry;
  }

  // spray-grid-v1: every map mesh (each instance of an instanced mesh) with its world bounding sphere, in
  // 8 m ground cells, built once per map. A press then reads the few cells around the crosshair instead of
  // walking all ~7000 map objects. Very large meshes (> 32 m across) sit in one list that is always checked.
  const CELL = 8;
  let grid = null;
  function eachMapMesh(map, visit, visibleOnly) {
    const instance = new Matrix4(), world = new Matrix4();
    const walk = object => {
      if (!object.isMesh || object.isSkinnedMesh || !object.geometry?.attributes?.position) return;
      if (object.isInstancedMesh) {
        for (let i = 0; i < object.count; i++) {
          object.getMatrixAt(i, instance);
          visit(object, world.multiplyMatrices(object.matrixWorld, instance));
        }
      } else visit(object, object.matrixWorld);
    };
    visibleOnly ? map.traverseVisible(walk) : map.traverse(walk);
  }
  function shown(object, map) {
    if (object.material?.visible === false) return false;
    for (let o = object; o && o !== map; o = o.parent) if (!o.visible) return false;
    return true;
  }

  // Visible map meshes whose bounding sphere is within `radius` of `point`.
  const sphereCentre = new Vector3();
  function nearbyMeshes(map, point, radius) {
    const found = [];
    if (grid?.map === map) {
      const stamp = ++grid.stamp;
      const take = entry => {
        if (entry.seen === stamp) return;
        entry.seen = stamp;
        const dx = entry.x - point.x, dy = entry.y - point.y, dz = entry.z - point.z, reach = entry.r + radius;
        if (dx * dx + dy * dy + dz * dz <= reach * reach && shown(entry.object, map)) found.push(entry);
      };
      for (const entry of grid.big) take(entry);
      for (let cx = Math.floor((point.x - radius) / CELL); cx <= Math.floor((point.x + radius) / CELL); cx++)
        for (let cz = Math.floor((point.z - radius) / CELL); cz <= Math.floor((point.z + radius) / CELL); cz++)
          for (const entry of grid.cells.get(cx * 65536 + cz) ?? []) take(entry);
      return found;
    }
    // map not gridded yet (first second after it loads): walk it
    eachMapMesh(map, (object, matrixWorld) => {
      if (!object.material || object.material.visible === false) return;
      const geometry = object.geometry;
      geometry.boundingSphere || geometry.computeBoundingSphere();
      const sphere = geometry.boundingSphere;
      sphereCentre.copy(sphere.center).applyMatrix4(matrixWorld);
      if (sphereCentre.distanceTo(point) <= sphere.radius * matrixWorld.getMaxScaleOnAxis() + radius)
        found.push({ geometry, world: matrixWorld.clone() });
    }, true);
    return found;
  }

  // Closest map triangle along the crosshair, within REACH.
  function aimHit(map, origin, direction) {
    const mid = origin.clone().addScaledVector(direction, REACH / 2);
    const inverse = new Matrix4(), o = new Vector3(), e = new Vector3();
    const va = new Vector3(), vb = new Vector3(), vc = new Vector3();
    let best = null, bestT = 1;
    for (const { geometry, world } of nearbyMeshes(map, mid, REACH / 2)) {
      const { P, I, tris, boxes } = indexOf(geometry);
      inverse.copy(world).invert();
      o.copy(origin).applyMatrix4(inverse);
      e.copy(origin).addScaledVector(direction, REACH).applyMatrix4(inverse).sub(o); // local segment, t in 0..1
      const ix = 1 / e.x, iy = 1 / e.y, iz = 1 / e.z;
      for (let c = 0, chunks = boxes.length / 6; c < chunks; c++) {
        const b = c * 6;
        let t0 = (boxes[b] - o.x) * ix, t1 = (boxes[b + 3] - o.x) * ix;
        let lo = Math.min(t0, t1), hi = Math.max(t0, t1);
        t0 = (boxes[b + 1] - o.y) * iy; t1 = (boxes[b + 4] - o.y) * iy;
        lo = Math.max(lo, Math.min(t0, t1)); hi = Math.min(hi, Math.max(t0, t1));
        t0 = (boxes[b + 2] - o.z) * iz; t1 = (boxes[b + 5] - o.z) * iz;
        lo = Math.max(lo, Math.min(t0, t1)); hi = Math.min(hi, Math.max(t0, t1));
        if (!(hi >= Math.max(lo, 0)) || lo > bestT) continue;
        for (let t = c * CHUNK, end = Math.min(tris, t + CHUNK); t < end; t++) {
          const a = (I ? I[t * 3] : t * 3) * 3, bb = (I ? I[t * 3 + 1] : t * 3 + 1) * 3, cc = (I ? I[t * 3 + 2] : t * 3 + 2) * 3;
          // Moller-Trumbore, both sides
          const e1x = P[bb] - P[a], e1y = P[bb + 1] - P[a + 1], e1z = P[bb + 2] - P[a + 2];
          const e2x = P[cc] - P[a], e2y = P[cc + 1] - P[a + 1], e2z = P[cc + 2] - P[a + 2];
          const px = e.y * e2z - e.z * e2y, py = e.z * e2x - e.x * e2z, pz = e.x * e2y - e.y * e2x;
          const det = e1x * px + e1y * py + e1z * pz;
          if (Math.abs(det) < 1e-12) continue;
          const inv = 1 / det, sx = o.x - P[a], sy = o.y - P[a + 1], sz = o.z - P[a + 2];
          const u = (sx * px + sy * py + sz * pz) * inv;
          if (u < 0 || u > 1) continue;
          const qx = sy * e1z - sz * e1y, qy = sz * e1x - sx * e1z, qz = sx * e1y - sy * e1x;
          const v = (e.x * qx + e.y * qy + e.z * qz) * inv;
          if (v < 0 || u + v > 1) continue;
          const hitT = (e2x * qx + e2y * qy + e2z * qz) * inv;
          if (hitT < 0 || hitT >= bestT) continue;
          bestT = hitT;
          va.set(P[a], P[a + 1], P[a + 2]).applyMatrix4(world);
          vb.set(P[bb], P[bb + 1], P[bb + 2]).applyMatrix4(world);
          vc.set(P[cc], P[cc + 1], P[cc + 2]).applyMatrix4(world);
          best = { normal: new Vector3().subVectors(vc, vb).cross(new Vector3().subVectors(va, vb)).normalize() };
        }
      }
    }
    if (!best || !best.normal.lengthSq()) return null;
    best.point = origin.clone().addScaledVector(direction, bestT * REACH);
    return best;
  }

  // Unreal-style decal: keep map triangles inside the box that face the projector, clip them to the box.
  function buildDecal(map, toWorld, toDecal, halfX, halfY) {
    const out = [], uvs = [];
    const box = [[0, -halfX], [0, halfX], [1, -halfY], [1, halfY], [2, -BACK], [2, FRONT]];
    const local = new Matrix4(), boxToLocal = new Matrix4(), inverse = new Matrix4(), corner = new Vector3();
    const a = new Vector3(), b = new Vector3(), c = new Vector3(), e1 = new Vector3(), e2 = new Vector3();
    const centre = new Vector3().setFromMatrixPosition(toWorld);
    const clipPolygon = poly => {
      for (const [axis, limit] of box) {
        const sign = limit < 0 ? -1 : 1, keep = p => p[axis] * sign <= limit * sign;
        const next = [];
        for (let i = 0; i < poly.length; i++) {
          const p = poly[i], q = poly[(i + 1) % poly.length], pin = keep(p), qin = keep(q);
          if (pin) next.push(p);
          if (pin !== qin) {
            const t = (limit - p[axis]) / (q[axis] - p[axis]);
            next.push([p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t, p[2] + (q[2] - p[2]) * t]);
          }
        }
        poly = next;
        if (poly.length < 3) return poly;
      }
      return poly;
    };
    for (const { geometry, world } of nearbyMeshes(map, centre, Math.hypot(halfX, halfY, BACK))) {
      const { P, I, tris, boxes } = indexOf(geometry);
      // decal box as an axis-aligned box in the mesh's own space, for the chunk test
      boxToLocal.multiplyMatrices(inverse.copy(world).invert(), toWorld);
      let x0 = Infinity, y0 = Infinity, z0 = Infinity, x1 = -Infinity, y1 = -Infinity, z1 = -Infinity;
      for (const sx of [-halfX, halfX]) for (const sy of [-halfY, halfY]) for (const sz of [-BACK, FRONT]) {
        corner.set(sx, sy, sz).applyMatrix4(boxToLocal);
        x0 = Math.min(x0, corner.x); y0 = Math.min(y0, corner.y); z0 = Math.min(z0, corner.z);
        x1 = Math.max(x1, corner.x); y1 = Math.max(y1, corner.y); z1 = Math.max(z1, corner.z);
      }
      local.multiplyMatrices(toDecal, world);
      const m = local.elements;
      const vertex = (i, v) => {
        const x = P[i * 3], y = P[i * 3 + 1], z = P[i * 3 + 2];
        return v.set(m[0] * x + m[4] * y + m[8] * z + m[12], m[1] * x + m[5] * y + m[9] * z + m[13], m[2] * x + m[6] * y + m[10] * z + m[14]);
      };
      for (let ch = 0, chunks = boxes.length / 6; ch < chunks; ch++) {
        const k = ch * 6;
        if (boxes[k] > x1 || boxes[k + 3] < x0 || boxes[k + 1] > y1 || boxes[k + 4] < y0 || boxes[k + 2] > z1 || boxes[k + 5] < z0) continue;
        for (let t = ch * CHUNK, end = Math.min(tris, t + CHUNK); t < end; t++) {
          vertex(I ? I[t * 3] : t * 3, a); vertex(I ? I[t * 3 + 1] : t * 3 + 1, b); vertex(I ? I[t * 3 + 2] : t * 3 + 2, c);
          if (Math.max(a.x, b.x, c.x) < -halfX || Math.min(a.x, b.x, c.x) > halfX ||
            Math.max(a.y, b.y, c.y) < -halfY || Math.min(a.y, b.y, c.y) > halfY ||
            Math.max(a.z, b.z, c.z) < -BACK || Math.min(a.z, b.z, c.z) > FRONT) continue;
          e1.subVectors(b, a); e2.subVectors(c, a); e1.cross(e2);
          const length = e1.length();
          if (!length || e1.z / length < .1) continue; // back faces and surfaces seen edge-on
          const poly = clipPolygon([[a.x, a.y, a.z], [b.x, b.y, b.z], [c.x, c.y, c.z]]);
          for (let n = 1; n + 1 < poly.length; n++) for (const p of [poly[0], poly[n], poly[n + 1]]) {
            out.push(p[0], p[1], p[2]);
            uvs.push(p[0] / (2 * halfX) + .5, p[1] / (2 * halfY) + .5);
          }
        }
      }
    }
    if (!out.length) return null;
    const geometry = new BufferGeometry();
    geometry.setAttribute('position', new Float32BufferAttribute(out, 3));
    geometry.setAttribute('uv', new Float32BufferAttribute(uvs, 2));
    return geometry;
  }

  function playSound() {
    try { globalThis.__aimLocalAudio?.playWallSpray?.(); } catch (error) { console.warn('Wall spray sound:', error); }
  }

  function clear() {
    generation++;
    current?.removeFromParent();
    current?.geometry.dispose();
    current = null;
    nextPlacement = 0;
  }

  function show(map, toWorld, toDecal) {
    const halfY = SIZE / 2, halfX = halfY * ART.aspect;
    const geometry = buildDecal(map, toWorld, toDecal, halfX, halfY);
    if (!geometry) return;
    current?.removeFromParent();
    current?.geometry.dispose();
    current = new Mesh(geometry, material);
    current.name = 'Wall spray';
    current.matrixAutoUpdate = false;
    current.matrix.copy(toWorld);
    current.matrixWorldNeedsUpdate = true;
    current.renderOrder = 2;
    current.frustumCulled = false;
    // Paint-in runs off the render itself, so it keeps time with the game's frames in either mode.
    revealStart = performance.now();
    uniforms.uSprayUpper.value = 2;
    current.onBeforeRender = () => {
      uniforms.uSprayUpper.value = 2 - Math.min(1, (performance.now() - revealStart) / REVEAL_MS);
    };
    stage.scene.add(current);
  }

  function place() {
    if (disposed || !isRunning() || document.pointerLockElement !== stage.canvas || performance.now() < nextPlacement) return;
    const map = getMap();
    if (!map) return;
    const camera = stage.camera;
    camera.updateMatrixWorld(); // the map's own matrices are kept current by the game's renderer every frame
    const origin = new Vector3().setFromMatrixPosition(camera.matrixWorld);
    const direction = new Vector3().setFromMatrixColumn(camera.matrixWorld, 2).negate().normalize();
    const hit = aimHit(map, origin, direction);
    if (!hit) return;
    const normal = hit.normal;
    if (normal.dot(direction) > 0) normal.negate();

    // Walls keep the picture upright; floors and ceilings turn it to the way the player looks.
    let decalUp = up.clone().addScaledVector(normal, -normal.dot(up));
    if (decalUp.lengthSq() < .04) {
      decalUp = direction.clone();
      if (normal.y < 0) decalUp.negate();
      decalUp.addScaledVector(normal, -normal.dot(decalUp));
      if (decalUp.lengthSq() < 1e-6) return;
    }
    decalUp.normalize();
    const right = new Vector3().crossVectors(decalUp, normal).normalize();
    const toWorld = new Matrix4().makeBasis(right, decalUp, normal).setPosition(hit.point);
    const toDecal = toWorld.clone().invert();

    nextPlacement = performance.now() + COOLDOWN_MS;
    playSound();
    if (material) return show(map, toWorld, toDecal);
    const stamp = ++generation; // art still loading (only right after start): place it when it lands
    loadArtwork().then(() => {
      if (stamp === generation && material && isRunning() && getMap() === map) show(map, toWorld, toDecal);
    });
  }

  return {
    place,
    clear,
    dispose() {
      disposed = true;
      clearTimeout(warmTimer);
      clear();
      material?.dispose();
      artwork?.dispose();
      mask?.dispose();
      for (const image of bitmaps) image.close();
      bitmaps = [];
    }
  };
}
