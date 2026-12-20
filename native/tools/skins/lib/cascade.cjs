'use strict';
// Generic reader for the cooked Cascade JSON dumps produced by tools/skins/extract
// (`Extract.exe json <regex> <dir>`). It resolves ObjectPath indices instead of relying on
// export order, so it works for any weapon skin's FXC and particle system packages.
const fs = require('node:fs');

function readJson(file) {
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

function firstValue(dist) {
  if (!dist) return null;
  const values = dist.Table?.Values;
  if (values) return values;
  const vec = dist.MinValueVec;
  if (vec) return [vec.X, vec.Y, vec.Z];
  if (dist.MinValue !== undefined) return [dist.MinValue];
  if (dist.Constant !== undefined) return [dist.Constant];
  return null;
}

function vec3(dist, fallback = [0, 0, 0]) {
  const value = firstValue(dist);
  return value ? value.slice(0, 3) : fallback;
}

function scalar(dist, fallback = 1) {
  const value = firstValue(dist);
  return value ? value[0] : fallback;
}

function reference(index, ref) {
  if (!ref) return null;
  const match = /\.(\d+)$/.exec(ref.ObjectPath || '');
  return match ? index.get(Number(match[1])) : null;
}

// One package JSON is a flat export list. Returns the emitters of a ParticleSystem package.
function emitters(document) {
  const index = new Map();
  for (let i = 0; i < document.length; i++) index.set(i, document[i]);
  const result = [];
  for (const exportEntry of document) {
    if (!/ParticleSpriteEmitter|ParticleMeshEmitter/.test(exportEntry.Type)) continue;
    for (const lodRef of exportEntry.Properties?.LODLevels || []) {
      const lod = reference(index, lodRef);
      if (!lod) continue;
      const modules = new Map();
      const add = ref => {
        const module = reference(index, ref);
        if (!module) return;
        // A disabled module does not run. PivotOffset is the exception: Cascade bakes it into the
        // emitter pivot without checking bEnabled.
        if (module.Properties?.bEnabled === false &&
            module.Type !== 'ParticleModulePivotOffset') return;
        modules.set(module.Type.replace('ParticleModule', ''), module.Properties || {});
      };
      add(lod.Properties?.RequiredModule);
      add(lod.Properties?.SpawnModule);
      add(lod.Properties?.TypeDataModule);
      for (const ref of lod.Properties?.Modules || []) add(ref);

      const required = modules.get('Required') || {};
      const typeData = modules.get('TypeDataMesh') || {};
      const size = vec3(modules.get('Size')?.StartSize, [1, 1, 1]);
      const location = vec3(modules.get('Location')?.StartLocation, [0, 0, 0]);
      const rotation = vec3(modules.get('MeshRotation')?.StartRotation, [0, 0, 0]);
      const color = vec3(modules.get('Color')?.StartColor, [1, 1, 1]);
      const alpha = scalar(modules.get('Color')?.StartAlpha, 1) *
        scalar(modules.get('ColorScaleOverLife')?.AlphaScaleOverLife, 1);
      const lifetime = scalar(modules.get('Lifetime')?.Lifetime, 1);
      const pivot = modules.get('PivotOffset')?.PivotOffset;
      const spawn = modules.get('Spawn') || {};
      const material = required.Material?.ObjectName || required.Material?.ObjectPath || '';
      const mesh = typeData.Mesh?.ObjectName || typeData.Mesh?.ObjectPath || '';
      const dynamic = (modules.get('ParameterDynamic')?.DynamicParams || []).map(parameter => ({
        name: parameter.ParamName,
        values: parameter.ParamValue?.Table?.Values || null,
        timeScale: parameter.ParamValue?.Table?.TimeScale ?? 1,
        timeBias: parameter.ParamValue?.Table?.TimeBias ?? 0
      }));
      result.push({
        emitter: exportEntry.Properties?.EmitterName || '',
        kind: mesh ? 'mesh' : 'sprite',
        material: String(material).split("'")[1] || String(material),
        materialPath: required.Material?.ObjectPath || '',
        mesh: String(mesh).split("'")[1] || String(mesh),
        meshPath: typeData.Mesh?.ObjectPath || '',
        size, location, rotation, color, alpha, lifetime,
        delay: scalar(required.EmitterDelay, 0),
        subUv: [required.SubImages_Horizontal || 1, required.SubImages_Vertical || 1],
        duration: scalar(required.EmitterDuration, 0),
        enabled: lod.Properties?.bEnabled !== false,
        dynamic,
        pivot: pivot ? [pivot.X, pivot.Y] : [0, 0],
        local: !!required.bUseLocalSpace,
        rate: firstValue(spawn.Rate),
        bursts: (spawn.BurstList?.Bursts || []).map(burst => ({
          count: burst.Count, time: burst.Time
        })),
        peak: lod.Properties?.PeakActiveParticles,
        modules: [...modules.keys()],
        // Enabled module properties by short type name, for translators that need more than the
        // summary fields above.
        props: Object.fromEntries(modules)
      });
    }
  }
  return result;
}

// FXC packages list their particle systems in component arrays. Both the while-equipped
// component ("Weapon Particle Info") and the firing component ("FXs1P") are supported.
function fxcParticles(document) {
  const result = [];
  const pick = (object, prefix) => {
    for (const [key, value] of Object.entries(object || {})) {
      if (key.startsWith(prefix)) return value;
    }
    return undefined;
  };
  const add = (attach, system, offset, rotation, arms = false) => {
    if (!system) return;
    result.push({
      attach: typeof attach === 'string' && attach ? attach : 'Root',
      system: system.split('/').pop().split('.')[0],
      systemPath: system,
      offset: offset || [0, 0, 0],
      rotation: rotation || [0, 0, 0],
      ...(arms ? { arms: true } : {})
    });
  };
  for (const entry of document) {
    const properties = entry.Properties || {};
    for (const item of [...(properties['Weapon Particle Info'] || []),
      ...(properties.ParticleInfo || [])]) {
      const system = pick(item, 'Particle_') || pick(item, 'FX_');
      const attach = pick(item, 'VFXAttachPoint_') || pick(item, 'AttachPoint_');
      const transform = pick(item, 'SpawnTransform_');
      add(attach, system?.AssetPathName,
        vector(pick(item, 'ParticleSpawnLocationOffset_')) || vector(transform?.Translation),
        rotator(pick(item, 'ParticleSpawnRotationOffset_')) || rotator(transform?.Rotation));
    }
    for (const item of properties['Character Particle Info'] || []) {
      const system = pick(item, 'Particle_') || pick(item, 'FX_');
      const attach = pick(item, 'VFXAttachPoint_') || pick(item, 'AttachPoint_');
      const transform = pick(item, 'SpawnTransform_');
      add(attach, system?.AssetPathName,
        vector(pick(item, 'ParticleSpawnLocationOffset_')) || vector(transform?.Translation),
        rotator(pick(item, 'ParticleSpawnRotationOffset_')) || rotator(transform?.Rotation),
        true);
    }
    for (const item of properties.FXs1P || []) {
      const system = pick(item, 'FX_');
      const attach = pick(item, 'AttachPointName_') || pick(item, 'AttachPoint_');
      const transform = pick(item, 'SpawnTransform_');
      add(attach, system?.AssetPathName,
        vector(transform?.Translation), rotator(transform?.Rotation));
    }
    if (properties.SmokeEffect?.ObjectPath || properties.SmokeEffect?.ObjectName) {
      // Keep the package path so the caller can load the exact system instead of the first file
      // with a matching name (which can be a chroma variant).
      add('Root', properties.SmokeEffect.ObjectPath || properties.SmokeEffect.ObjectName);
    }
  }
  return result;
}

function vector(value) {
  return value && value.X !== undefined ? [value.X, value.Y, value.Z] : null;
}

function rotator(value) {
  return value && value.Pitch !== undefined ? [value.Roll, value.Pitch, value.Yaw] : null;
}

function findFile(dir, stem) {
  for (const entry of fs.readdirSync(dir, { withFileTypes: true }).sort((a, b) =>
    a.name < b.name ? -1 : 1)) {
    const full = require('node:path').join(dir, entry.name);
    if (entry.isDirectory()) {
      const found = findFile(full, stem);
      if (found) return found;
    } else if (entry.name === stem) {
      return full;
    }
  }
  return null;
}

module.exports = { readJson, emitters, fxcParticles, firstValue, vec3, scalar, findFile };
