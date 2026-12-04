'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');

const [work, assets] = process.argv.slice(2);
assert(work && assets, 'Usage: node tools/agents/stage-kayo-face.cjs <extract-work> <local-asset-root>');
const grenadier = 'ShooterGame/Content/Characters/Grenadier/S0';
const output = path.join(assets, 'agent-effects');
const sourceFiles = new Map();

function exportsAt(asset) {
  return JSON.parse(fs.readFileSync(path.join(work, 'json', grenadier, asset + '.json'), 'utf8'));
}

function assetPath(object, extension) {
  const match = /^\/Game\/Characters\/Grenadier\/S0\/(.+)\.\d+$/.exec(object.ObjectPath);
  assert(match, 'Expected a Grenadier asset reference: ' + object.ObjectPath);
  const file = match[1] + extension;
  const name = path.basename(file);
  const source = path.join(work, 'gltf', grenadier, file);
  assert(fs.statSync(source).isFile(), 'Missing local asset ' + source);
  assert(!sourceFiles.has(name) || sourceFiles.get(name) === source, 'Duplicate asset name ' + name);
  sourceFiles.set(name, source);
  return 'agent-effects/' + name;
}

function parameters(entries) {
  return Object.fromEntries(entries.map(entry => [entry.ParameterInfo.Name, entry.ParameterValue]));
}

function moduleName(reference) {
  return reference.ObjectName.split(':').at(-1).slice(0, -1);
}

const states = {};
const face = { emissiveGain: 1, glitchUvScale: 0, states };
for (const [state, clip] of Object.entries({
  idle: 'Idle', fire: 'Firing', ads: 'ADS', ads_fire: 'ADS_Firing', hit_react: 'HitReact',
})) {
  const animation = exportsAt('3P/Anims/TP_Grenadier_S0_Face_' + clip);
  const { ParticleSystem } = animation.find(entry => entry.Type.startsWith('AnimNotifyState_')).Properties;
  const name = ParticleSystem.ObjectPath.split('/').at(-1).split('.')[0];
  const particle = exportsAt('VFX/' + name);
  const lod = particle.find(entry => entry.Type === 'ParticleLODLevel' && entry.Properties.bEnabled !== false).Properties;
  const module = ref => particle.find(entry => entry.Name === moduleName(ref)).Properties;
  const meshRef = module(lod.TypeDataModule).Mesh;
  const materialRef = module(lod.RequiredModule).Material;
  const materialName = materialRef.ObjectPath.split('/').at(-1).split('.')[0];
  const material = exportsAt('VFX/Materials/' + materialName)[0].Properties;
  const textures = parameters(material.TextureParameterValues);
  const scalars = parameters(material.ScalarParameterValues);
  const colors = parameters(material.VectorParameterValues);
  const rgb = ({ R, G, B }) => [R, G, B];
  const seconds = animation.find(entry => entry.Type === 'AnimSequence').Properties.SequenceLength;
  const columns = scalars.Columns;
  const rows = scalars.Rows;
  assert(columns > 0 && rows > 0 && seconds > 0);
  assert(colors.ColorFresnel.R === 0 && colors.ColorFresnel.G === 0);
  states[state] = {
    atlas: assetPath(textures.Flipbook, '.png'),
    columns, rows, startFrame: 0, frameCount: columns * rows,
    // shortcut: use the material's Time scalar as the frame rate until the cooked shader is decoded.
    fps: scalars.Time ?? 25,
    loop: state === 'idle' || state === 'ads',
    holdSeconds: seconds,
    colorA: rgb(colors.ColorA),
    colorB: rgb(colors.ColorB),
    pixelBlue: colors.ColorFresnel.B,
  };
  const mesh = assetPath(meshRef, '.glb');
  assert(!face.mesh || face.mesh === mesh, 'Expression uses a different visor mesh');
  if (state === 'idle') {
    const prop = (kind, key) => module(lod.Modules.find(ref => ref.ObjectName.includes(kind)))[key].Table.Values;
    face.mesh = mesh;
    face.pixelMask = assetPath(textures.Texture, '.png');
    face.localOffset = prop('ParticleModuleLocation', 'StartLocation');
    face.localRotationDeg = prop('ParticleModuleMeshRotation', 'StartRotation').map(turns => turns * 360);
    assert.equal(face.localOffset.length, 3);
    assert.equal(face.localRotationDeg.length, 3);
  }
}
states.death = { visible: false, startFrame: 0, frameCount: 1, fps: 0, loop: false };

fs.mkdirSync(output, { recursive: true });
for (const [name, source] of sourceFiles) fs.copyFileSync(source, path.join(output, name));
const descriptor = path.join(output, 'kayo-face.json');
fs.writeFileSync(descriptor + '.tmp', JSON.stringify(face, null, 2) + '\n', 'utf8');
fs.renameSync(descriptor + '.tmp', descriptor);
console.log('Staged local visor meshes and flipbooks in ' + output);
