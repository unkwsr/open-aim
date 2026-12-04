// Rogue Vandal idle laser (VFX_Rogue_Idel_Laser_P, spawned by FXC_AK_Rogue_WhileEquipped_1P_Smoke_Lv3 on Root).
// Reconstruction for this renderer: an emitter flare + hot dot, a soft glow beam and a thin hot core running forward
// from the source spawn point, in the chroma's exported variant colours. Spec written by tools/import-rogue-vandal.mjs
// (manifest.rogueLaser). Marker rogue-vandal-fx-v1.
// Also draws the Lv3 idle glows (rogue-vandal-fx.{json,bin}: exported light-strip meshes and glow sprites, additive, in the
// chroma's variant colours), loaded once and shared.
import {
  AdditiveBlending, BufferAttribute, BufferGeometry, CanvasTexture, Color, DoubleSide, Float32BufferAttribute, Group, Mesh,
  MeshBasicMaterial, ShaderMaterial, Sprite, SpriteMaterial, SRGBColorSpace, TextureLoader
} from '/studio/vendor/three.module.js';

const beamShader = {
  vertexShader: `varying vec2 vUv; void main(){ vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`,
  fragmentShader: `uniform vec3 color; uniform float opacity, sharpness, fade;
    varying vec2 vUv;
    void main(){
      float across = pow(max(0.0, 1.0 - abs(vUv.x * 2.0 - 1.0)), sharpness);
      float along = smoothstep(0.0, 0.03, vUv.y) * pow(1.0 - vUv.y, fade);
      gl_FragColor = vec4(color * across * along * opacity, 1.0);
    }`
};

// Two crossed ribbons along +Z (u across the ribbon, v along it).
function ribbon(length, width) {
  const h = width / 2, p = [], uv = [], index = [];
  for (const [ax, ay] of [[1, 0], [0, 1]]) {
    const first = p.length / 3;
    p.push(-h * ax, -h * ay, 0, h * ax, h * ay, 0, h * ax, h * ay, length, -h * ax, -h * ay, length);
    uv.push(0, 0, 1, 0, 1, 1, 0, 1);
    index.push(first, first + 1, first + 2, first, first + 2, first + 3);
  }
  const geometry = new BufferGeometry();
  geometry.setAttribute('position', new Float32BufferAttribute(p, 3));
  geometry.setAttribute('uv', new Float32BufferAttribute(uv, 2));
  geometry.setIndex(index);
  return geometry;
}

function beam(spec, color) {
  const material = new ShaderMaterial({
    uniforms: { color: { value: new Color().setRGB(...color) }, opacity: { value: spec.opacity },
      sharpness: { value: spec.sharpness }, fade: { value: spec.fade } },
    ...beamShader, transparent: true, depthWrite: false, blending: AdditiveBlending, side: DoubleSide, toneMapped: false
  });
  const mesh = new Mesh(ribbon(spec.length, spec.width), material);
  mesh.frustumCulled = false;
  return mesh;
}

function glowTexture() {
  const canvas = document.createElement('canvas');
  canvas.width = canvas.height = 64;
  const g = canvas.getContext('2d'), gradient = g.createRadialGradient(32, 32, 0, 32, 32, 32);
  gradient.addColorStop(0, 'rgba(255,255,255,1)');
  gradient.addColorStop(.25, 'rgba(255,255,255,.55)');
  gradient.addColorStop(1, 'rgba(255,255,255,0)');
  g.fillStyle = gradient;
  g.fillRect(0, 0, 64, 64);
  return new CanvasTexture(canvas);
}

let glowPack = null;
function loadGlowPack(stem) {
  glowPack ??= Promise.all([fetch('/aim-viewmodel/' + stem + '.json').then(r => r.json()),
    fetch('/aim-viewmodel/' + stem + '.bin').then(r => r.arrayBuffer())])
    .catch(error => { console.warn('Rogue glow unavailable', error); glowPack = null; return null; });
  return glowPack;
}

function buildGlows(group, pack, variant, radial, owned) {
  const [data, bin] = pack, loader = new TextureLoader(), textures = new Map();
  const texture = file => {
    if (!file) return radial;
    if (!textures.has(file)) {
      const t = loader.load('/aim-viewmodel/' + file);
      t.colorSpace = SRGBColorSpace;
      textures.set(file, t);
      owned.textures.push(t);
    }
    return textures.get(file);
  };
  for (const part of data.parts) {
    const color = new Color().setRGB(...part.color[variant]);
    if (part.kind === 'mesh') {
      const geometry = new BufferGeometry();
      geometry.setAttribute('position', new BufferAttribute(new Float32Array(bin, part.offset, part.verts * 3), 3));
      geometry.setAttribute('uv', new BufferAttribute(new Float32Array(bin, part.offset + part.verts * 12, part.verts * 2), 2));
      geometry.setIndex(new BufferAttribute(new Uint16Array(bin, part.offset + part.verts * 20, part.indices), 1));
      const material = new MeshBasicMaterial({ color, map: part.texture ? texture(part.texture) : null, transparent: true,
        depthWrite: false, blending: AdditiveBlending, side: DoubleSide, toneMapped: false });
      const mesh = new Mesh(geometry, material);
      mesh.name = 'rogue-glow:' + part.name;
      mesh.frustumCulled = false;
      owned.meshes.push(mesh);
      group.add(mesh);
    } else {
      const material = new SpriteMaterial({ map: texture(part.texture), color, transparent: true, depthWrite: false,
        blending: AdditiveBlending, toneMapped: false });
      const sprite = new Sprite(material);
      sprite.name = 'rogue-glow:' + part.name;
      sprite.position.fromArray(part.position);
      sprite.scale.set(part.size[0], part.size[1], 1);
      sprite.frustumCulled = false;
      owned.sprites.push(sprite);
      group.add(sprite);
    }
  }
}

export function createRogueLaser(gun, spec) {
  const root = gun.skeleton?.bones.find(bone => bone.name === 'Root');
  if (!spec || !root) return null;
  const group = new Group();
  group.name = 'rogue-laser';
  group.position.fromArray(spec.origin);
  const glow = beam(spec.glowBeam, spec.glow), core = beam(spec.coreBeam, spec.core);
  const texture = glowTexture();
  const sprite = (size, color, opacity) => {
    const material = new SpriteMaterial({ map: texture, color: new Color().setRGB(...color), opacity, transparent: true,
      depthWrite: false, blending: AdditiveBlending, toneMapped: false });
    const s = new Sprite(material);
    s.scale.set(size, size, 1);
    s.frustumCulled = false;
    return s;
  };
  const flare = sprite(spec.flareSize, spec.glow, .9), dot = sprite(spec.dotSize, spec.core, 1);
  group.add(glow, core, flare, dot);
  root.add(group);
  const glows = new Group(), owned = { meshes: [], sprites: [], textures: [] };
  glows.name = 'rogue-glow';
  root.add(glows);
  let disposed = false;
  if (spec.glowPack) loadGlowPack(spec.glowPack).then(pack => { if (pack && !disposed) buildGlows(glows, pack, spec.glowVariant, texture, owned); });
  return {
    group,
    glows,
    update(visible) { group.visible = visible; glows.visible = visible; },
    dispose() {
      disposed = true;
      group.removeFromParent(); glows.removeFromParent();
      for (const mesh of owned.meshes) { mesh.geometry.dispose(); mesh.material.dispose(); }
      for (const sprite of owned.sprites) sprite.material.dispose();
      for (const t of owned.textures) t.dispose();
      for (const part of [glow, core]) { part.geometry.dispose(); part.material.dispose(); }
      flare.material.dispose(); dot.material.dispose(); texture.dispose();
    }
  };
}
