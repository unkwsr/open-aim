// Reads FModel JSON exports of Unreal Cascade ParticleSystems into plain emitter records.
const fs = require('node:fs');

// Distribution table -> constant ([v] or [x,y,z]) or curve {times, values} when it has several entries.
function table(d) {
  const t = d?.Table;
  if (!t?.Values?.length) return null;
  const stride = t.EntryStride || 1, count = t.EntryCount || 1;
  if (count <= 1) return { value: t.Values.slice(0, stride) };
  const step = 1 / Math.max(1, count - 1), scale = t.TimeScale ?? 1, bias = t.TimeBias ?? 0;
  // Op 2/3 tables store a min/max pair per entry; keep the first value.
  const width = t.Op >= 2 ? stride / 2 : stride;
  const values = [];
  for (let i = 0; i < count; i++) values.push(t.Values.slice(i * stride, i * stride + width));
  // UE lookup: entry = (time - TimeBias) * TimeScale, so entry i sits at i / TimeScale + TimeBias
  return { curve: values, times: values.map((_, i) => scale ? i / scale + bias : i * step), value: values[0] };
}

function readSystem(file) {
  const items = JSON.parse(fs.readFileSync(file));
  const at = ref => ref?.ObjectPath ? items[+ref.ObjectPath.split('.').pop()] : null;
  const system = items.find(e => e.Type === 'ParticleSystem');
  const name = system.Name;
  return (system.Properties.Emitters ?? []).map(ref => {
    const emitter = at(ref);
    const lod = at(emitter.Properties.LODLevels[0]).Properties;
    const required = at(lod.RequiredModule).Properties;
    const typeData = lod.TypeDataModule ? at(lod.TypeDataModule) : null;
    const spawn = lod.SpawnModule ? at(lod.SpawnModule).Properties : null;
    const modules = (lod.Modules ?? []).map(at).filter(Boolean)
      .filter(m => m.Properties?.bEnabled !== false).map(m => ({ type: m.Type.replace('ParticleModule', ''), p: m.Properties }));
    const mod = type => modules.find(m => m.type === type)?.p;
    const td = typeData?.Properties ?? {};
    const life = table(mod('Lifetime')?.Lifetime)?.value[0] ?? 0;
    const bursts = spawn?.BurstList ?? [];
    const rate = table(spawn?.Rate)?.value[0] ?? 0;
    const color = mod('Color'), scaleLife = mod('ColorScaleOverLife'), overLife = mod('ColorOverLife');
    return {
      system: name, emitter: emitter.Properties.EmitterName ?? emitter.Name, enabled: lod.bEnabled !== false,
      material: required.Material?.ObjectPath?.split('.')[0] ?? null,
      kind: typeData?.Type === 'ParticleModuleTypeDataMesh' ? 'mesh' : typeData ? typeData.Type.replace('ParticleModuleTypeData', '').toLowerCase() : 'sprite',
      mesh: td.Mesh?.ObjectPath?.split('.')[0] ?? null,
      meshRotation: table(td.RollPitchYawRange)?.value ?? [0, 0, 0],
      localSpace: required.bUseLocalSpace !== false,
      origin: required.EmitterOrigin ? [required.EmitterOrigin.X, required.EmitterOrigin.Y, required.EmitterOrigin.Z] : [0, 0, 0],
      rotation: required.EmitterRotation ? [required.EmitterRotation.Roll ?? 0, required.EmitterRotation.Pitch ?? 0, required.EmitterRotation.Yaw ?? 0] : [0, 0, 0],
      delay: required.EmitterDelay ?? 0, duration: required.EmitterDuration ?? 1, loops: required.EmitterLoops ?? 0,
      subUV: required.SubImages_Horizontal > 1 || required.SubImages_Vertical > 1 ? [required.SubImages_Horizontal ?? 1, required.SubImages_Vertical ?? 1] : null,
      life, rate, bursts: bursts.map(b => ({ count: b.Count, time: b.Time ?? 0 })),
      size: table(mod('Size')?.StartSize)?.value ?? [1, 1, 1],
      sizeLife: table(mod('SizeMultiplyLife')?.LifeMultiplier),
      location: table(mod('Location')?.StartLocation)?.value ?? [0, 0, 0],
      startRotation: table(mod('MeshRotation')?.StartRotation)?.value ?? null,
      spriteRotation: table(mod('Rotation')?.StartRotation)?.value?.[0] ?? null,
      velocity: table(mod('Velocity')?.StartVelocity)?.value ?? null,
      color: table(color?.StartColor ?? overLife?.ColorOverLife)?.value ?? [1, 1, 1],
      alpha: table(color?.StartAlpha ?? overLife?.AlphaOverLife)?.value?.[0] ?? 1,
      colorLife: table(scaleLife?.ColorScaleOverLife), alphaLife: table(scaleLife?.AlphaScaleOverLife ?? overLife?.AlphaOverLife),
      dynamic: (mod('ParameterDynamic')?.DynamicParams ?? []).map(d => ({ name: d.ParamName, value: table(d.ParamValue) })),
      // Valorant's per-chroma particle colours (AresParticleModuleVariantColor): [base, v1, v2, v3] as [r, g, b, a]
      variantColors: (p => p && ['BaseColor', 'Variant1Color', 'Variant2Color', 'Variant3Color'].map(k => p[k] && [p[k].R, p[k].G, p[k].B, p[k].A]))(modules.find(m => m.type === 'AresVariantColor')?.p),
      modules: modules.map(m => m.type)
    };
  });
}

// Unreal FRotator (degrees) -> quaternion acting on packed (Unreal-basis) coordinates.
function rotatorQuat(roll, pitch, yaw) {
  const r = x => x * Math.PI / 180, [SR, CR, SP, CP, SY, CY] = [Math.sin(r(roll)), Math.cos(r(roll)), Math.sin(r(pitch)), Math.cos(r(pitch)), Math.sin(r(yaw)), Math.cos(r(yaw))];
  // FRotationMatrix rows = images of X, Y, Z (row-vector convention) -> columns here
  const X = [CP * CY, CP * SY, SP], Y = [SR * SP * CY - CR * SY, SR * SP * SY + CR * CY, -SR * CP], Z = [-(CR * SP * CY + SR * SY), CY * SR - CR * SP * SY, CR * CP];
  const m11 = X[0], m21 = X[1], m31 = X[2], m12 = Y[0], m22 = Y[1], m32 = Y[2], m13 = Z[0], m23 = Z[1], m33 = Z[2];
  const tr = m11 + m22 + m33;
  let q;
  if (tr > 0) { const s = 0.5 / Math.sqrt(tr + 1); q = [(m32 - m23) * s, (m13 - m31) * s, (m21 - m12) * s, 0.25 / s]; }
  else if (m11 > m22 && m11 > m33) { const s = 2 * Math.sqrt(1 + m11 - m22 - m33); q = [0.25 * s, (m12 + m21) / s, (m13 + m31) / s, (m32 - m23) / s]; }
  else if (m22 > m33) { const s = 2 * Math.sqrt(1 + m22 - m11 - m33); q = [(m12 + m21) / s, 0.25 * s, (m23 + m32) / s, (m13 - m31) / s]; }
  else { const s = 2 * Math.sqrt(1 + m33 - m11 - m22); q = [(m13 + m31) / s, (m23 + m32) / s, 0.25 * s, (m21 - m12) / s]; }
  // packed = FModel glTF basis = Unreal with Y mirrored: P M P with P = diag(1,-1,1)
  return [-q[0], q[1], -q[2], q[3]].map(v => +v.toFixed(6));
}

module.exports = { readSystem, table, rotatorQuat };
