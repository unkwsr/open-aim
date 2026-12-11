import * as T from '/studio/vendor/three.module.js';
import {EffectComposer} from '/studio/vendor/addons/postprocessing/EffectComposer.js';
import {RenderPass} from '/studio/vendor/addons/postprocessing/RenderPass.js';
import {UnrealBloomPass} from '/studio/vendor/addons/postprocessing/UnrealBloomPass.js';
import {FullScreenQuad} from '/studio/vendor/addons/postprocessing/Pass.js';

const directory = '/aim-viewmodel/meridian-vfx/';
const variants = ['base', 'v1', 'v2', 'v3'];
const layer = 21;
const occlusionLayer = 22;
const capacity = 6;
const bloomByRenderer = new WeakMap();
let assets;

async function fetchAsset(name) {
  const response = await fetch(directory + name);
  if (!response.ok) throw new Error(`Meridian ${name}: HTTP ${response.status}`);
  return response;
}

async function texture(name, srgb = false) {
  const bitmap = await createImageBitmap(await (await fetchAsset(name)).blob(), {
    imageOrientation: 'flipY', premultiplyAlpha: 'none', colorSpaceConversion: 'none',
  });
  const value = new T.Texture(bitmap);
  value.colorSpace = srgb ? T.SRGBColorSpace : T.NoColorSpace;
  value.minFilter = T.LinearFilter;
  value.magFilter = T.LinearFilter;
  value.generateMipmaps = false;
  value.needsUpdate = true;
  return value;
}

function geometry(blob, layout) {
  const result = new T.BufferGeometry();
  for (const [name, width] of [['position', 3], ['normal', 3], ['uv', 2], ['color', 4]]) {
    if (layout[name]) result.setAttribute(name, new T.BufferAttribute(new Float32Array(blob, ...layout[name]), width));
  }
  result.setIndex(new T.BufferAttribute(new Uint32Array(blob, ...layout.index), 1));
  if (!result.hasAttribute('normal')) result.computeVertexNormals();
  return result;
}

export function loadMeridianFx() {
  assets ??= Promise.all([fetchAsset('vfx.json').then(r => r.json()), fetchAsset('meshes.bin').then(r => r.arrayBuffer())])
    .then(async ([config, blob]) => {
      const {textures: names, meshes} = config;
      const [textures, gradient, ...masks] = await Promise.all([
        Promise.all(names.map(async name => [name, await texture(name + '.png', name.startsWith('LUT_'))])),
        texture('gradient.png', true), ...variants.map(name => texture(name === 'base' ? 'aem.png' : `aem-${name}.png`)),
      ]);
      const sprite = new T.PlaneGeometry(1, 1);
      const white = new T.DataTexture(new Uint8Array([255, 255, 255, 255]), 1, 1);
      white.needsUpdate = true;
      return {config, textures: new Map(textures), meshes: new Map(Object.entries(meshes).map(([name, layout]) => [name, geometry(blob, layout)])),
        gradient, masks, sprite, white};
    }).catch(error => { assets = null; throw error; });
  return assets;
}

export function applyMeridianIridescence(material, assets, chroma) {
  const row = variants.indexOf(chroma);
  const {iridescence: spec, lutCount} = assets.config;
  const previous = material.onBeforeCompile, key = material.customProgramCacheKey;
  const uniforms = {
    sosGradient: {value: assets.gradient}, sosAem: {value: assets.masks[row]},
    sosPalette: {value: assets.textures.get('LUT_SeaOfStars_BackBody_TEX')},
    sosIridescence: {value: new T.Vector4(spec.scale, spec.movement, spec.offset, 1 - (row + .5) / lutCount)},
    sosChroma: {value: row === 0 ? 0 : 1},
    sosDirection: {value: new T.Vector3(...spec.direction).normalize()},
  };
  material.onBeforeCompile = function (shader, renderer) {
    previous.call(this, shader, renderer);
    Object.assign(shader.uniforms, uniforms);
    shader.fragmentShader = shader.fragmentShader.replace('#include <common>', `#include <common>
      uniform sampler2D sosGradient, sosAem, sosPalette;
      uniform vec4 sosIridescence;
      uniform vec3 sosDirection;
      uniform float sosChroma;`)
      .replace('#include <map_fragment>', `#include <map_fragment>
      vec3 sosView = normalize(vViewPosition);
      vec2 uvSOS = vMapUv;
      vec4 sosMask = texture2D(sosAem, uvSOS);
      float sosFacing = dot(sosView, sosDirection) * sosIridescence.x;
      float sosAt = clamp(sosMask.b + sosFacing * sosIridescence.y + sosIridescence.z, 0.0, 1.0);
      vec3 sosColor = texture2D(sosGradient, vec2(sosAt, sosIridescence.w)).rgb;
      vec3 sosTint = texture2D(sosPalette, vec2(sosAt, sosIridescence.w)).rgb;
      sosColor = mix(sosColor, sosTint * (.2 + dot(sosColor, vec3(.2126,.7152,.0722))), sosChroma);
      diffuseColor.rgb = mix(diffuseColor.rgb, sosColor, smoothstep(.06, .6, sosMask.b) * .52);`);
  };
  material.customProgramCacheKey = function () { return key.call(this) + ':meridian-iridescence'; };
  return material;
}

export function applyMeridianDisplay(material, assets, chroma) {
  const glow = assets.config.surfaceGlow[variants.indexOf(chroma)];
  const previous = material.onBeforeCompile, key = material.customProgramCacheKey;
  const palette = {value: new T.Color(...glow)};
  material.onBeforeCompile = function (shader, renderer) {
    previous.call(this, shader, renderer);
    shader.uniforms.sosDisplay = palette;
    shader.fragmentShader = shader.fragmentShader.replace('#include <common>', '#include <common>\nuniform vec3 sosDisplay;')
      .replace('#include <emissivemap_fragment>', `#include <emissivemap_fragment>
        float sosMask = max(totalEmissiveRadiance.r, max(totalEmissiveRadiance.g, totalEmissiveRadiance.b));
        totalEmissiveRadiance = sosDisplay * sosMask * .92;`);
  };
  material.customProgramCacheKey = function () { return key.call(this) + ':meridian-display'; };
  return material;
}

const vertexShader = `
  attribute vec4 particleColor;
  attribute vec2 particleLife;
  #ifdef MERIDIAN_VERTEX_COLOR
    attribute vec4 color;
  #endif
  varying vec2 vUV;
  varying vec3 vNormal, vView;
  varying vec4 vColor;
  varying vec2 vLife;
  void main() {
    vec4 p;
    #ifdef MERIDIAN_BILLBOARD
      vec4 center = modelViewMatrix * instanceMatrix * vec4(0.,0.,0.,1.);
      float sx = length((modelViewMatrix * vec4(instanceMatrix[0].xyz, 0.)).xyz);
      float sy = length((modelViewMatrix * vec4(instanceMatrix[1].xyz, 0.)).xyz);
      p = center + vec4(position.x * sx, position.y * sy, 0., 0.);
      vNormal = vec3(0.,0.,1.);
    #else
      p = modelViewMatrix * instanceMatrix * vec4(position,1.);
      mat3 instanceNormal = mat3(instanceMatrix);
      vec3 squareScale = vec3(dot(instanceNormal[0],instanceNormal[0]),dot(instanceNormal[1],instanceNormal[1]),dot(instanceNormal[2],instanceNormal[2]));
      vNormal = normalMatrix * instanceNormal * (normal / max(vec3(.00001), squareScale));
    #endif
    vUV = uv;
    vView = -p.xyz;
    vColor = particleColor;
    #ifdef MERIDIAN_VERTEX_COLOR
      vColor *= color;
    #endif
    vLife = particleLife;
    gl_Position = projectionMatrix * p;
  }`;

const fragmentShader = `
  uniform sampler2D maskMap, lutMap;
  uniform vec2 tiles, lutRange;
  uniform float t, row, adsFade, hdr, textured, surfaceMix;
  uniform vec3 surfaceColor;
  varying vec2 vUV;
  varying vec3 vNormal, vView;
  varying vec4 vColor;
  varying vec2 vLife;
  void main() {
    vec2 side = min(vUV, 1. - vUV);
    float edge = smoothstep(0., .18, side.x) * smoothstep(0., .18, side.y);
    float grazing = smoothstep(.08, .38, abs(dot(normalize(vNormal), normalize(vView))));
    vec2 uv = vUV;
    #ifdef MERIDIAN_SUBUV
      float frame = min(tiles.x * tiles.y - 1., floor(vLife.x * tiles.x * tiles.y));
      vec2 tile = vec2(mod(frame, tiles.x), tiles.y - 1. - floor(frame / tiles.x));
      uv = (tile + mix(vec2(.012), vec2(.988), uv)) / tiles;
    #else
      uv.x = .015 + .97 * uv.x + .012 * sin(t * .7 + vLife.y * 6.283);
    #endif
    vec4 texel = texture2D(maskMap, uv);
    vec2 centered = 2. * vUV - 1.;
    float radial = 1. - smoothstep(.10,.99,length(centered));
    float luma = mix(radial * radial, dot(texel.rgb, vec3(.2126,.7152,.0722)), textured);
    float alpha = vColor.a * adsFade * edge * grazing;
    float lookup = clamp((luma - lutRange.x) / max(.05, lutRange.y - lutRange.x), 0., 1.);
    vec3 palette = texture2D(lutMap, vec2(lookup, row)).rgb;
    float luminance = max(palette.r, max(palette.g, palette.b));
    palette = mix(palette, surfaceColor * (.38 + .62 * luminance), surfaceMix);
    #ifdef MERIDIAN_SMOKE
      float mask = smoothstep(.06, .79, luma * texel.a);
      gl_FragColor = vec4(max(palette, vec3(.015)) * vColor.rgb, clamp(alpha * mask * .52, 0., .5));
    #else
      float mask = smoothstep(.015, .70, luma) * texel.a;
      vec3 tint = palette * vColor.rgb;
      tint /= max(1., max(tint.r, max(tint.g, tint.b)));
      vec3 light = tint * (hdr > .5 ? 5. : .6);
      gl_FragColor = vec4(light, clamp(alpha * mask * mix(.40, .78, textured), 0., .7));
    #endif
    #include <colorspace_fragment>
  }`;

function createBloom(renderer, scene, camera) {
  const target = new T.WebGLRenderTarget(1, 1, {type: T.HalfFloatType});
  const composer = new EffectComposer(renderer, target);
  composer.setPixelRatio(1);
  composer.renderToScreen = false;
  const source = new RenderPass(scene, camera, null, 0, 0);
  const depthMaterial = new T.MeshDepthMaterial({colorWrite: false});
  const depth = new RenderPass(scene, camera, depthMaterial, 0, 0);
  const drawDepth = depth.render;
  depth.render = function () {
    this.camera.layers.set(occlusionLayer);
    try { drawDepth.apply(this, arguments); }
    finally { this.camera.layers.set(layer); }
  };
  source.clear = false;
  const glow = new UnrealBloomPass(new T.Vector2(1, 1), .44, .35, 1.15);
  composer.addPass(depth);
  composer.addPass(source);
  composer.addPass(glow);
  const material = new T.ShaderMaterial({
    depthTest: false, depthWrite: false, transparent: true, blending: T.AdditiveBlending, toneMapped: false,
    uniforms: {halo: {value: glow.renderTargetsHorizontal[0].texture}},
    vertexShader: 'varying vec2 p; void main(){p=uv; gl_Position=vec4(position.xy,0.,1.);}',
    fragmentShader: `uniform sampler2D halo; varying vec2 p;
      void main(){vec3 c=texture2D(halo,p).rgb;gl_FragColor=vec4(.45*c/(1.+c),1.);}`,
  });
  const quad = new FullScreenQuad(material);
  const size = new T.Vector2();
  let w = 0, h = 0;
  return {
    users: 0,
    render(scene, camera) {
      const originalTarget = renderer.getRenderTarget();
      if (originalTarget) size.set(originalTarget.width, originalTarget.height);
      else renderer.getDrawingBufferSize(size);
      const width = Math.max(2, Math.floor(size.x / 2)), height = Math.max(2, Math.floor(size.y / 2));
      if (width !== w || height !== h) { composer.setSize(width, height); w = width; h = height; }
      const mask = camera.layers.mask, clear = renderer.autoClear;
      source.scene = depth.scene = scene;
      source.camera = depth.camera = camera;
      camera.layers.set(layer);
      try {
        composer.render(0);
        renderer.setRenderTarget(originalTarget);
        renderer.autoClear = false;
        quad.render(renderer);
      } finally {
        renderer.setRenderTarget(originalTarget);
        renderer.autoClear = clear;
        camera.layers.mask = mask;
      }
    },
    dispose() { composer.dispose(); glow.dispose(); material.dispose(); depthMaterial.dispose(); },
  };
}

function createEmitter(item, source, data, chroma, bone, surface, mode) {
  const sprite = item.kind !== 'mesh';
  const geometry = (data.meshes.get(item.mesh) ?? data.sprite).clone();
  if (!sprite && surface) {
    geometry.computeBoundingBox();
    if (geometry.boundingBox.getCenter(new T.Vector3()).length() > .06) geometry.center();
  }
  const rgba = new T.InstancedBufferAttribute(new Float32Array(capacity * 4), 4).setUsage(T.DynamicDrawUsage);
  const lifetimes = new T.InstancedBufferAttribute(new Float32Array(capacity * 2), 2).setUsage(T.DynamicDrawUsage);
  geometry.setAttribute('particleColor', rgba);
  geometry.setAttribute('particleLife', lifetimes);
  const smoke = item.blend === 'smoke';
  const material = new T.ShaderMaterial({
    transparent: true, depthWrite: false, side: T.DoubleSide, toneMapped: false,
    blending: smoke ? T.NormalBlending : T.AdditiveBlending,
    defines: {
      ...(sprite && {MERIDIAN_BILLBOARD: 1}), ...(smoke && {MERIDIAN_SMOKE: 1}),
      ...(item.subUV[0] * item.subUV[1] > 1 && {MERIDIAN_SUBUV: 1}),
      ...(geometry.hasAttribute('color') && {MERIDIAN_VERTEX_COLOR: 1}),
    },
    uniforms: {
      maskMap: {value: data.textures.get(item.texture) ?? data.white},
      lutMap: {value: data.textures.get(item.lut) ?? data.white},
      tiles: {value: new T.Vector2(...item.subUV)},
      lutRange: {value: new T.Vector2(Math.min(.90, Math.max(0, item.lutMin)), Math.max(.4, Math.min(1, item.lutMax)))},
      t: {value: 0}, row: {value: 1 - ((chroma + item.lutVariant + .5) % data.config.lutCount) / data.config.lutCount},
      adsFade: {value: 1}, hdr: {value: 0},
      textured: {value: data.textures.has(item.texture) ? 1 : 0},
      surfaceColor: {value: new T.Color(...data.config.surfaceGlow[chroma])},
      surfaceMix: {value: surface ? .86 : 0},
    },
    vertexShader, fragmentShader,
  });
  const mesh = new T.InstancedMesh(geometry, material, capacity);
  mesh.name = `meridian-vfx:${mode}:${item.name}`;
  mesh.frustumCulled = false;
  mesh.castShadow = false;
  mesh.instanceMatrix.setUsage(T.DynamicDrawUsage);
  mesh.visible = false;
  mesh.count = 0;
  if (!smoke) mesh.layers.enable(layer);
  mesh.scale.setScalar(100);
  bone.add(mesh);
  const position = new T.Vector3(), scale = new T.Vector3(), rotation = new T.Quaternion();
  const euler = new T.Euler(...item.rotation.map(t => t * 2 * Math.PI));
  const matrix = new T.Matrix4();
  rotation.setFromEuler(euler);
  const socketRotation = new T.Quaternion();
  if (source.rotation) socketRotation.fromArray(source.rotation).normalize();
  if (source.euler) socketRotation.setFromEuler(euler.set(...source.euler.map(angle => T.MathUtils.degToRad(angle)), 'ZYX'));
  rotation.premultiply(socketRotation);
  return {mesh, rgba, lifetimes, uniforms: material.uniforms, position, scale, rotation, socketRotation, matrix,
    smoke, item, source, surface, tint: item.colors[source.palette ?? chroma]};
}

function curve(samples, age, channel = 0) {
  const frame = age * (samples.length - 1), i = Math.floor(frame);
  const start = samples[i][channel];
  return start + ((samples[i + 1]?.[channel] ?? start) - start) * (frame - i);
}

function appendParticle(emitter, seconds, seed) {
  const {mesh, item, source, position, scale, rotation, socketRotation, matrix, rgba, lifetimes, tint, smoke, surface} = emitter;
  if (seconds < 0 || seconds >= item.life || mesh.count >= capacity) return;
  const life = seconds / item.life;
  const i = mesh.count++;
  const alpha = curve(item.alphaCurve, life) * curve(item.alphaScale, life) * tint[3];
  const fade = Math.min(1, life / .045, (1 - life) / .16);
  const intensity = Math.min(3, Math.max(0, (1 - tint[3]) * .3 + 1));
  const variation = item.rate || smoke ? (seed * .61803398875 % 1) - .5 : 0;
  const spread = smoke ? .032 * life : .004 * life;
  position.set(item.position[0] + item.velocity[0] * seconds + spread * variation,
    item.position[1] + item.velocity[1] * seconds + spread * variation,
    item.position[2] + item.velocity[2] * seconds).applyQuaternion(socketRotation);
  position.x += source.offset[0];
  position.y += source.offset[1];
  position.z += source.offset[2];
  for (let axis = 0; axis < 3; axis++) {
    const component = item.kind === 'sprite' ? Math.min(axis, 1) : axis;
    const size = (item.size[component] || item.size[0] || .01) * source.scale[axis];
    const limit = item.kind === 'sprite' ? (surface ? .10 : item.texture ? .25 : .10) : surface ? 2 : 6;
    scale.setComponent(axis, Math.max(.00002, Math.min(limit, Math.abs(size * curve(item.sizeCurve, life, component)))));
  }
  matrix.compose(position, rotation, scale);
  mesh.setMatrixAt(i, matrix);
  rgba.setXYZW(i, Math.min(3, curve(item.colorCurve, life, 0) * curve(item.colorScale, life, 0) * tint[0] * intensity),
    Math.min(3, curve(item.colorCurve, life, 1) * curve(item.colorScale, life, 1) * tint[1] * intensity),
    Math.min(3, curve(item.colorCurve, life, 2) * curve(item.colorScale, life, 2) * tint[2] * intensity),
    Math.max(0, Math.min(1, alpha * fade)));
  lifetimes.setXY(i, life, variation + .5);
}

function spawn(emitter, age, persistent) {
  const {item, mesh} = emitter;
  if (!Number.isFinite(age) || age < item.delay) return;
  age -= item.delay;
  const duration = Math.max(.01, item.duration);
  const laps = persistent || !item.loops ? Infinity : item.loops;
  const lap = Math.min(laps - 1, Math.floor(age / duration));
  const current = age - lap * duration;
  for (const [at, count] of item.bursts) {
    for (let n = 0; n < count && mesh.count < capacity; n++) appendParticle(emitter, current - at, n + lap * 13);
    if (lap > 0) {
      for (let n = 0; n < count && mesh.count < capacity; n++) appendParticle(emitter, current + duration - at, n + (lap - 1) * 13);
    }
  }
  const rate = Math.min(24, item.rate);
  if (rate > 0) {
    const last = Math.floor(Math.min(age, duration * laps) * rate);
    for (let n = last; n >= 0 && n > last - capacity && mesh.count < capacity; n--) appendParticle(emitter, age - n / rate, n);
  }
}

export function createMeridianFx(assets, skin, rig) {
  const colorIndex = variants.indexOf(skin.chroma);
  const actions = assets.config.actions[skin.chroma];
  const groups = {};
  const all = [];
  const mounts = [];
  const findBone = name => rig.bones[rig.index.get(name)];
  for (const [mode, sources] of Object.entries(actions)) {
    groups[mode] = [];
    for (const source of sources) {
      const bone = findBone(source.anchor) ?? findBone('Root');
      if (!bone) throw new Error(`Meridian VFX requires socket ${source.anchor}`);
      // Equip and inspect offsets are authored in rifle-root axes even though
      // their parent is the rear socket. Remove its rest orientation once.
      const rootAxes = (mode === 'equip' || mode === 'inspect') && source.anchor === 'SOS_Rear_Panel';
      let mount = bone;
      if (rootAxes) {
        mount = new T.Group();
        mount.quaternion.copy(bone.quaternion).invert();
        bone.add(mount);
        mounts.push(mount);
      }
      for (const item of assets.config.systems[source.system]) {
        const surface = rootAxes || mode === 'idle' || mode === 'reload' || source.system.includes('BaseBody');
        let entries = [[item, source, mount]];
        if (mode === 'inspect' && item.name === 'LightGlow') {
          // Both sides of the actual emissive magazine window, in Magazine_Main space.
          const flare = {...item, position: [0, 0, 0], size: [.10, .016, .016]};
          entries = [-1, 1].map(side => [flare, {...source, offset: [-.016, side * .007, -.065]}, findBone('Magazine_Main')]);
        } else if (mode === 'reload') {
          // The exported charge and vent emitters share a rear-panel parent.
          // The weapon's charge socket and fixed vents move independently here.
          const z = item.delay >= 1.8 ? .079 : .166;
          const socket = {...source, offset: [.012, .094, z]};
          entries = [[{...item, position: [0, 0, 0]}, socket, findBone('Root')]];
        }
        for (const [part, settings, node] of entries) {
          const emitter = createEmitter(part, settings, assets, colorIndex, node, surface, mode);
          groups[mode].push(emitter);
          all.push(emitter);
        }
      }
    }
  }
  let bloom, bloomRenderer, active = false, started = 0, last = -Infinity, visible = false;
  function clear() {
    for (const {mesh} of all) { mesh.visible = false; mesh.count = 0; }
    active = visible = false;
  }
  function updateGroup(group, frame, age, state, ads, shots = false) {
    for (const emitter of group) {
      const {mesh, uniforms, source, rgba, lifetimes} = emitter;
      mesh.count = 0;
      const block = source.hide.includes(state) || (source.states.length > 0 && !source.states.includes(
        state === 'Idle' ? 'Idle' : state === 'Fire' ? 'Firing' : state === 'Equip' ? 'Equipping' : state === 'Reload' ? 'Reloading' : 'Inspecting'));
      const fade = source.hide.includes('ADS') ? Math.max(0, 1 - ads * 2) : group === groups.idle ? 1 - ads * .78 : 1;
      if (!block && fade > 0) {
        if (shots) {
          const events = frame.shots;
          for (let i = events.length - 1; i >= Math.max(0, events.length - capacity) && events[i] >= started; i--) {
            spawn(emitter, frame.seconds - events[i], false);
          }
        } else {
          spawn(emitter, age, group === groups.idle);
        }
      }
      mesh.visible = mesh.count > 0;
      if (mesh.visible) {
        uniforms.t.value = frame.seconds;
        uniforms.adsFade.value = fade;
        mesh.instanceMatrix.needsUpdate = rgba.needsUpdate = lifetimes.needsUpdate = true;
        if (!emitter.smoke) active = true;
      }
    }
  }
  return {
    update(frame, show, equip, reload, inspect, ads) {
      if (!show || frame.hidden || (frame.selectedVandalSkin && frame.selectedVandalSkin !== skin.id)) {
        if (visible) clear();
        return;
      }
      if (!visible || frame.seconds < last) {
        started = equip == null ? frame.seconds : frame.seconds - equip;
        visible = true;
      }
      last = frame.seconds;
      active = false;
      const fireAge = frame.seconds - (frame.shots.at(-1) ?? -Infinity);
      const state = reload != null ? 'Reload' : equip != null ? 'Equip' : inspect != null ? 'Inspect' : fireAge < .13 ? 'Fire' : 'Idle';
      updateGroup(groups.idle, frame, frame.seconds - started, state, ads);
      updateGroup(groups.equip, frame, equip, state, ads);
      updateGroup(groups.reload, frame, reload, state, ads);
      updateGroup(groups.inspect, frame, inspect, state, ads);
      const canFlash = state === 'Fire' || state === 'Idle';
      updateGroup(groups.fire, frame, null, state, ads, canFlash && ads < .55);
      updateGroup(groups.fireAds, frame, null, state, ads, canFlash && ads >= .55);
      updateGroup(groups.smoke, frame, null, state, ads, canFlash);
    },
    prepare(renderer, scene, camera) {
      if (!bloom && renderer.extensions.has('EXT_color_buffer_float')) {
        scene.traverse(object => { if (object.isSkinnedMesh) object.layers.enable(occlusionLayer); });
        bloom = bloomByRenderer.get(renderer);
        if (!bloom) { bloom = createBloom(renderer, scene, camera); bloomByRenderer.set(renderer, bloom); }
        bloom.users++;
        bloomRenderer = renderer;
      }
    },
    render(scene, camera) {
      if (!active || !bloom) return;
      for (const emitter of all) if (emitter.mesh.visible && !emitter.smoke) emitter.uniforms.hdr.value = 1;
      try { bloom.render(scene, camera); }
      finally { for (const emitter of all) emitter.uniforms.hdr.value = 0; }
    },
    dispose() {
      clear();
      for (const {mesh} of all) {
        mesh.removeFromParent();
        mesh.geometry.dispose();
        mesh.material.dispose();
        mesh.dispose();
      }
      for (const mount of mounts) mount.removeFromParent();
      if (bloom && --bloom.users === 0) { bloom.dispose(); bloomByRenderer.delete(bloomRenderer); }
    },
  };
}
