// Kuronami Naru-Kami inspect VFX player (data: tools/import-naru-kami-fx.mjs -> naru-kami-fx.{json,bin}).
// Katana inspect / Katana->Kunai use the "katana" set (FXC_..._Aggressive_Inspect_Lv2); Kunai inspect / Kunai->Katana
// use the "kunai" set (FXC_..._Assassin_Inspect_Lv2). Each part appears after its Cascade start delay, fades in and
// out over its lifetime, and water/trail meshes scroll their texture. A later melee event or the end of the set stops
// it. Additive, unlit, static shapes: a reconstruction of the Cascade systems for this renderer. Marker naru-kami-v1.
import {
  AdditiveBlending, BufferAttribute, BufferGeometry, CanvasTexture, Color, DoubleSide, Group, Mesh, MeshBasicMaterial,
  RepeatWrapping, ShaderMaterial, Sprite, SpriteMaterial, SRGBColorSpace, TextureLoader, Vector3
} from '/studio/vendor/three.module.js';

let packPromise = null;
const loadPack = stem => packPromise ??= Promise.all([
  fetch('/aim-viewmodel/' + stem + '.json').then(r => { if (!r.ok) throw Error(stem + '.json ' + r.status); return r.json(); }),
  fetch('/aim-viewmodel/' + stem + '.bin').then(r => { if (!r.ok) throw Error(stem + '.bin ' + r.status); return r.arrayBuffer(); })
]).catch(error => { console.warn('Naru-Kami inspect VFX unavailable', error); packPromise = null; return null; });

function radialTexture() {
  const canvas = document.createElement('canvas');
  canvas.width = canvas.height = 64;
  const g = canvas.getContext('2d'), gradient = g.createRadialGradient(32, 32, 0, 32, 32, 32);
  gradient.addColorStop(0, 'rgba(255,255,255,1)');
  gradient.addColorStop(.3, 'rgba(255,255,255,.5)');
  gradient.addColorStop(1, 'rgba(255,255,255,0)');
  g.fillStyle = gradient;
  g.fillRect(0, 0, 64, 64);
  return new CanvasTexture(canvas);
}

const chromaOf = id => /-purple$/.test(id) ? 'purple' : /-white$/.test(id) ? 'white' : /-black$/.test(id) ? 'black' : 'standard';

export function createNaruKamiFx(gun, stem, skinId) {
  const bones = gun.skeleton.bones, byName = n => bones.find(b => b.name === n);
  const anchors = { Root: byName('Root'), Weapon_Con_J_end: byName('Weapon_Con_J_end') };
  // Character-attached parts ("Character Particle Info") hang off the arm rig: find it above the knife's hand socket.
  const armBone = name => {
    let rootBone = null;
    for (let o = gun.parent; o; o = o.parent) if (o.isBone && o.name === 'Root') rootBone = o;
    if (!rootBone) for (let o = gun.parent; o; o = o.parent) if (o.isBone) rootBone = o;
    return name === 'Root' ? rootBone : rootBone?.getObjectByName(name) ?? rootBone;
  };
  const chroma = chromaOf(skinId);
  const loader = new TextureLoader(), radial = radialTexture(), textures = new Map(), geometries = new Map();
  const sets = {};                     // form -> [{object, part, material, map}]
  let data = null, bin = null, disposed = false, active = null;

  const texture = file => {
    if (!file) return radial;
    if (!textures.has(file)) {
      const t = loader.load('/aim-viewmodel/' + file);
      t.colorSpace = SRGBColorSpace;
      t.wrapS = t.wrapT = RepeatWrapping;
      textures.set(file, t);
    }
    return textures.get(file);
  };
  const geometry = part => {
    const key = part.offset;
    if (!geometries.has(key)) {
      const g = new BufferGeometry();
      g.setAttribute('position', new BufferAttribute(new Float32Array(bin, part.offset, part.verts * 3), 3));
      g.setAttribute('uv', new BufferAttribute(new Float32Array(bin, part.offset + part.verts * 12, part.verts * 2), 2));
      g.setIndex(new BufferAttribute(new Uint16Array(bin, part.offset + part.verts * 20, part.indices), 1));
      geometries.set(key, g);
    }
    return geometries.get(key);
  };
  const build = form => {
    if (sets[form] || !data?.sets[form]) return sets[form];
    let waterBodySeen = false;
    sets[form] = data.sets[form].filter(part => {
      // The three source body layers share identical geometry. Their original
      // Unreal material is not additive; stacking three solid reconstructions
      // clips the blade to white. Use one water shader on the shared mesh.
      if (form === 'katanaIdle' && part.system === 'Melee_Ninja2_Aggressive_Idle' && part.mesh === 'body_VFX_v2') {
        if (waterBodySeen) return false;
        waterBodySeen = true;
      }
      return true;
    }).map(part => {
      const color = new Color().setRGB(...part.color[chroma]);
      if (form === 'katanaIdle' && part.system === 'Melee_Ninja2_Aggressive_Idle' && chroma !== 'standard') {
        // The source variant module selects rows in a four-row color LUT.
        const tints={purple:[.29,.27,.55],white:[.72,.76,1],black:[.21,.22,.26]};
        color.setRGB(...tints[chroma]);
      }
      let object, material, map = null;
      if (part.kind === 'mesh') {
        if (form === 'katanaIdle' && part.mesh === 'body_VFX_v2') {
          const tint = {standard:[.13,.46,.74],purple:[.30,.30,.72],white:[.35,.48,.72],black:[.38,.43,.60]}[chroma];
          // Representative dark and light colors sampled from the four rows of
          // LUT_Melee_Ninja2_Idle_01; constants avoid tiny LUT mip artifacts.
          const low = {standard:[.165,.298,.569],purple:[.016,.008,.18],white:[.341,.365,.569],black:[.086,.090,.110]}[chroma];
          const high = {standard:[.72,1.02,1.08],purple:[.357,.365,.596],white:[1.08,1.10,1.13],black:[.243,.247,.302]}[chroma];
          const edgeTint = {standard:[0,0,0],purple:[.28,.25,.65],white:[.22,.23,.27],black:[0,0,0]}[chroma];
          material = new ShaderMaterial({ uniforms: { noiseMap:{value:texture('naru-fx-noise-highcontrast-tex.png')},
            causticMap:{value:texture('naru-fx-caustics-tex.png')},waterLow:{value:new Color().setRGB(...low)},waterHigh:{value:new Color().setRGB(...high)},waterEdge:{value:new Color().setRGB(...edgeTint)},waterTime:{value:0},waterReveal:{value:1} },
            vertexShader:'varying vec2 vWaterUv; varying float vBladeAlong; void main(){vWaterUv=uv;vBladeAlong=clamp((position.y-10.71)/85.02,0.0,1.0);gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.0);}',
            fragmentShader:`uniform sampler2D noiseMap,causticMap; uniform float waterTime,waterReveal; uniform vec3 waterLow,waterHigh,waterEdge; varying vec2 vWaterUv; varying float vBladeAlong;
              void main(){float reveal=waterReveal>=1.0 ? 1.0 : 1.0-smoothstep(waterReveal-.035,waterReveal+.035,vBladeAlong); if(reveal<=0.0) discard; vec2 p=vWaterUv;float n=texture2D(noiseMap,p*vec2(1.1,2.0)+vec2(.012,-.035)*waterTime).r;
                float n2=texture2D(noiseMap,p*vec2(2.4,1.7)+vec2(-.018,.026)*waterTime).r;
                float c=texture2D(causticMap,p*vec2(1.5,1.5)+vec2(-.014,.025)*waterTime).r;
                float wave=max(smoothstep(.025,.32,c)*(.5+.5*n2),smoothstep(.25,.65,.65*n+.35*n2)*.55);
                float edge=1.0-smoothstep(.02,.15,min(p.y,1.0-p.y));
                vec3 base=mix(waterLow,waterHigh,clamp(.23+n*.60,0.0,1.0));
                gl_FragColor=vec4(mix(base,waterHigh,clamp(wave*.85+edge*.55,0.0,.9))+waterEdge*edge,.88*reveal);}`,
            transparent:true,depthWrite:false,side:DoubleSide,toneMapped:false });
          material.userData.naruWater = true;
          // Preserve the diagnostic fields used by the existing VFX probe.
          material.opacity = .82; material.color = new Color().setRGB(...tint);
        } else {
          map = part.texture ? texture(part.texture).clone() : null;
          if (map) { map.needsUpdate = true; map.wrapS = map.wrapT = RepeatWrapping; }
          material = new MeshBasicMaterial({ color, map, transparent: true, opacity: 0, depthWrite: false,
            blending: AdditiveBlending, side: DoubleSide, toneMapped: false });
        }
        object = new Mesh(geometry(part), material);
      } else {
        if (part.subUV && part.texture) { map = texture(part.texture).clone(); map.needsUpdate = true; map.repeat.set(1 / part.subUV[0], 1 / part.subUV[1]); }
        material = new SpriteMaterial({ map: map ?? texture(part.texture), color, transparent: true, opacity: 0, depthWrite: false,
          blending: AdditiveBlending, toneMapped: false });
        object = new Sprite(material);
        object.scale.set(part.size[0], part.size[1], 1);
      }
      object.name = 'naru-fx:' + part.system + ':' + part.emitter;
      object.position.fromArray(part.position);
      object.frustumCulled = false;
      object.visible = false;
      // spawn transform from the controller entry: offset + rotation on a pivot at the attach bone
      const pivot = new Group();
      pivot.position.fromArray(part.spawnOffset);
      pivot.quaternion.fromArray(part.spawnRotation);
      pivot.add(object);
      const anchor = part.owner === 'character' ? armBone(part.attach) : (part.attach === 'Weapon_Con_J_end' ? anchors.Weapon_Con_J_end : anchors.Root);
      (anchor ?? anchors.Root)?.add(pivot);
      return { object, pivot, part, material, map };
    });
    return sets[form];
  };
  // Build both sets as soon as the pack arrives so textures are loaded before the first inspect.
  loadPack(stem).then(pack => { if (pack && !disposed) { [data, bin] = pack; for (const set of ['katana', 'kunai', 'katanaIdle', 'kunaiIdle']) build(set); } });

  // A short history of the actual water blade creates a continuous sweep as the
  // hand moves. The exported attack effects use Cascade; this ribbon is a
  // renderer reconstruction, driven by the same animated blade rather than a
  // fixed screen-space flash.
  const sweepPositions = new Float32Array(2 * 24 * 3), sweepAlpha = new Float32Array(2 * 24);
  const sweepGeometry = new BufferGeometry();
  sweepGeometry.setAttribute('position', new BufferAttribute(sweepPositions, 3));
  sweepGeometry.setAttribute('trailAlpha', new BufferAttribute(sweepAlpha, 1));
  const sweepIndices = [];
  for (let i = 0; i < 23; i++) sweepIndices.push(i*2, i*2+1, i*2+2, i*2+1, i*2+3, i*2+2);
  sweepGeometry.setIndex(sweepIndices); sweepGeometry.setDrawRange(0, 0);
  const sweepTint = {standard:[.18,.72,1],purple:[.48,.36,1],white:[.68,.82,1],black:[.43,.53,.7]}[chroma];
  const sweepMaterial = new ShaderMaterial({ transparent:true, depthWrite:false, side:DoubleSide,
    blending:AdditiveBlending, toneMapped:false,
    uniforms:{ tint:{value:new Color().setRGB(...sweepTint)}, noiseMap:{value:texture('naru-fx-noise-highcontrast-tex.png')} },
    vertexShader:'attribute float trailAlpha; varying float vAlpha; varying vec2 vUv; void main(){vAlpha=trailAlpha; vUv=uv; gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.0);}',
    fragmentShader:'uniform vec3 tint; uniform sampler2D noiseMap; varying float vAlpha; varying vec2 vUv; void main(){float n=texture2D(noiseMap,vUv*vec2(2.0,1.0)).r; float edge=smoothstep(0.0,.12,vUv.y)*(1.0-smoothstep(.88,1.0,vUv.y)); gl_FragColor=vec4(tint*(.5+.5*n),vAlpha*edge*.48);}' });
  const sweepUV = new Float32Array(2*24*2);
  for (let i=0;i<24;i++) { sweepUV[i*4]=i/23; sweepUV[i*4+1]=0; sweepUV[i*4+2]=i/23; sweepUV[i*4+3]=1; }
  sweepGeometry.setAttribute('uv',new BufferAttribute(sweepUV,2));
  const sweep = new Mesh(sweepGeometry,sweepMaterial); sweep.name='naru-fx:katana-swipe'; sweep.frustumCulled=false; sweep.visible=false;
  let sweepParent=gun; while(sweepParent.parent) sweepParent=sweepParent.parent; sweepParent.add(sweep);
  const trail=[], bladeBase=new Vector3(), bladeTip=new Vector3(); let sweepEvent=null, sweepLast=-Infinity;
  const updateSweep = (event, now, form, visible) => {
    const attacking=visible && form==='katana' && event && !event.inspect && !event.transform && now>=event.at && now-event.at<.8;
    if (!attacking || event.at!==sweepEvent || now<sweepLast || now-sweepLast>.12) { trail.length=0; sweepEvent=attacking?event.at:null; }
    if (attacking) {
      const blade=sets.katanaIdle?.find(e=>e.part.mesh==='body_VFX_v2')?.object;
      if (blade) {
        blade.updateWorldMatrix(true,false); sweepParent.updateWorldMatrix(true,false);
        bladeBase.set(0,10.71,0).applyMatrix4(blade.matrixWorld); bladeTip.set(0,95.73,0).applyMatrix4(blade.matrixWorld);
        sweepParent.worldToLocal(bladeBase); sweepParent.worldToLocal(bladeTip);
        if (now>sweepLast || !trail.length) trail.push({t:now,base:bladeBase.clone(),tip:bladeTip.clone()});
        while(trail.length>24 || (trail.length && now-trail[0].t>.14)) trail.shift();
      }
    }
    sweepLast=now; sweep.visible=attacking && trail.length>1;
    if (!sweep.visible) { sweepGeometry.setDrawRange(0,0); return; }
    for(let i=0;i<trail.length;i++) {
      const e=trail[i], alpha=Math.max(0,1-(now-e.t)/.14);
      e.base.toArray(sweepPositions,i*6); e.tip.toArray(sweepPositions,i*6+3);
      sweepAlpha[i*2]=sweepAlpha[i*2+1]=alpha;
    }
    sweepGeometry.attributes.position.needsUpdate=true; sweepGeometry.attributes.trailAlpha.needsUpdate=true;
    sweepGeometry.setDrawRange(0,(trail.length-1)*6);
  };

  const hideAll = () => { for (const [name, list] of Object.entries(sets)) if (!/Idle$/.test(name)) for (const e of list ?? []) e.object.visible = false; };
  // While-equipped glow of the current form (the Katana's long water blade, the Kunai's water edge): always on while the
  // knife is visible; water layers scroll slowly.
  const equipFinger = armBone('L_Index3'), equipFingerPosition = new Vector3();
  const idle = (form, visible, now, equipAt) => {
    const age = equipAt == null ? Infinity : now - equipAt;
    let reveal = 1;
    if (form === 'katana' && age >= 0 && age < .7) {
      reveal = 0;
      const blade = sets.katanaIdle?.find(e => e.material.userData.naruWater)?.object;
      // Before contact the hand passes behind the weapon. Once the fingertip
      // reaches the hilt, project it onto the water mesh's authored long axis.
      if (age >= .44 && blade && equipFinger?.name === 'L_Index3') {
        blade.updateWorldMatrix(true, false);
        equipFinger.updateWorldMatrix(true, false);
        blade.worldToLocal(equipFinger.getWorldPosition(equipFingerPosition));
        reveal = Math.max(0, Math.min(1, (equipFingerPosition.y - 10.71) / 85.02));
      }
    }
    for (const name of ['katanaIdle', 'kunaiIdle']) {
      const on = visible && name === (form === 'kunai' ? 'kunaiIdle' : 'katanaIdle');
      for (const e of sets[name] ?? []) {
        const bladePart = name === 'katanaIdle' && e.part.system === 'Melee_Ninja2_Aggressive_Idle';
        e.object.visible = on && (!bladePart || (e.material.userData.naruWater ? reveal > 0 : reveal >= .95));
        if (!e.object.visible) continue;
        if (e.material.userData.naruWater) { e.material.uniforms.waterTime.value = now; e.material.uniforms.waterReveal.value = reveal; }
        else e.material.opacity = (name === 'katanaIdle' ? Math.min(e.part.fade ?? 1, e.object.isSprite ? .14 : .18) : (e.part.fade ?? 1)) * (bladePart ? reveal : 1);
        if (e.map && e.part.trail) e.map.offset.set(0, -(now * .25) % 1);
      }
    }
  };

  return {
    get active() { return active; },
    update(snapshot, form, visible) {
      if (!data) return;
      const events = snapshot.melee ?? [], now = snapshot.seconds, last = events[events.length - 1];
      idle(form, visible, now, snapshot.equipAt);
      updateSweep(last, now, form, visible);
      // The newest event decides: an inspect or a transform starts its set; anything else stops the effect.
      let start = null;
      if (last?.inspect && now >= last.at) {
        const set = last.transform ? last.from : (last.form ?? form);
        start = { at: last.at, set: set === 'kunai' ? 'kunai' : 'katana' };
      }
      if (!start || !visible) { if (active) { hideAll(); active = null; } return; }
      if (active?.at !== start.at || active?.set !== start.set) { hideAll(); active = start; }
      const list = build(active.set);
      const t = now - active.at;
      let alive = false;
      for (const e of list ?? []) {
        const local = t - e.part.delay;
        const on = local >= 0 && local <= e.part.life;
        e.object.visible = on;
        if (!on) continue;
        alive = true;
        const u = local / e.part.life;
        e.material.opacity = Math.min(1, u / .15) * Math.min(1, (1 - u) / .35) * (e.part.fade ?? 1);
        if (e.map && e.part.trail) e.map.offset.set(0, -u);
      }
      if (!alive && t > 0 && list?.every(e => t > e.part.delay + e.part.life)) { hideAll(); }
    },
    dispose() {
      disposed = true;
      for (const list of Object.values(sets)) for (const e of list ?? []) { e.pivot.removeFromParent(); e.material.dispose(); e.map?.dispose(); }
      for (const g of geometries.values()) g.dispose();
      for (const t of textures.values()) t.dispose();
      sweep.removeFromParent(); sweepGeometry.dispose(); sweepMaterial.dispose();
      radial.dispose();
    }
  };
}
