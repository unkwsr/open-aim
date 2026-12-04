// Iso Double Tap world VFX (28 Nov 2026, iso-double-tap-v1): the shield orbs, their pop / timeout, the orb timer bar,
// and a screen-edge glow while your shield is up (flash when it forms, shatter flash when it blocks a hit).
// Drawn by the game's world overlay (OkAdunfX, next to reyna-display.mjs); runs where the game runs (the worker in
// Worker mode). The HUD slot is iso-hud.mjs on the main window.
//
// Reconstruction for Three.js of the game's Cascade systems (they don't run outside Unreal), from
// exports/auto/iso-e-vfx/.../Characters/Sequoia/S0/VFX/E:
//  - SEQ_E_ShieldOrb_PS: LoopingSphere (size 50 cm, SEQ_E_ShieldOrb2_MI with SEQ_E_OrbShapes_TFX scrolling -0.8 V),
//    Rim (SEQ_E_OrbRim_MI: fresnel power 4 x2), frame (SEQ_E_OrbFrame_MI + SEQ_E_OrbFrame_TFX, rotate .1/s),
//    FakeGlow 130-170 cm; colours 0.066/0.036/0.667 (deep blue-violet), 0.70/0.25/1 (violet), 1.25/1.05/3 (hot lavender).
//  - SEQ_E_ShieldOrbBreak_PS: HotFlare, expanding rims (size x1.35 -> 2.6 over life), SEQ_E_ShieldBreakGlow_TFX.
//  - GameObject_Sequoia_E_Orb: timer widget 50 x 7 cm, 46 cm below the orb, life 3 s.
import * as T from '/studio/vendor/three.module.js';
import { createIsoArena } from './iso-arena.mjs'; // iso-arena-v1: the Kill Contract dimension around the duel
import { createIsoBotShield } from './iso-bot-shield.mjs'; // iso-bot-shield-v1: Iso's shield on the duel bot

const ROOT = new URL('./iso-fx/', import.meta.url);
const ORB_R = .25, FRAME = .62, GLOW = 1.5, ORB_LIFE = 3, BAR_W = .5, BAR_H = .07, BAR_Y = -.46;
const BIRTH = .25, POP = .4, TIMEOUT = .3;
const DEEP = new T.Color(.066, .036, .667), VIOLET = new T.Color(.70, .25, 1), HOT = new T.Color(1, .84, 1);
const FRAME_TINT = new T.Color(.38, .24, 1); // frame reads blue-violet (0.70/0.25/1 x the deep base), not pink

export function createIsoDisplay() {
  const scene = new T.Scene(), screenScene = new T.Scene(), screenCam = new T.OrthographicCamera(-1, 1, 1, -1, 0, 1);
  const common = { transparent: true, depthWrite: false, toneMapped: false };
  let ready = false, failed = false, loading = false, warmed = false, now = 0, lastSeconds = -1, state = null;
  let frameTex = null, shapesTex = null, glowTex = null;
  const live = new Map(), exits = [];
  const eye = new T.Vector3(), size2 = new T.Vector2();

  const coreMat = new T.ShaderMaterial({ ...common, blending: T.AdditiveBlending,
    uniforms: { map: { value: null }, time: { value: 0 }, alpha: { value: 1 }, deep: { value: DEEP }, violet: { value: VIOLET }, hot: { value: HOT } },
    vertexShader: `varying vec3 vN,vV;varying vec2 vUv;void main(){vUv=uv;vec4 mv=modelViewMatrix*vec4(position,1.);vN=normalize(normalMatrix*normal);vV=normalize(-mv.xyz);gl_Position=projectionMatrix*mv;}`,
    fragmentShader: `uniform sampler2D map;uniform float time,alpha;uniform vec3 deep,violet,hot;varying vec3 vN,vV;varying vec2 vUv;
      void main(){float f=1.-clamp(dot(normalize(vN),normalize(vV)),0.,1.);float rim=min(pow(f,4.)*2.*2.,1.2);
        vec3 s=texture2D(map,vec2(vUv.x*2.,vUv.y*.5-time*.8)).rgb;float shape=s.r*(1.-s.b*.5);
        vec3 c=deep*1.1+violet*shape*.35+mix(violet,hot,.45)*rim*.8;gl_FragColor=vec4(c*alpha,1.);}`,
  });
  const spriteMat = (tint, add = true) => new T.ShaderMaterial({ ...common, depthTest: true, blending: add ? T.AdditiveBlending : T.NormalBlending,
    uniforms: { map: { value: null }, alpha: { value: 1 }, tint: { value: tint.clone() }, spin: { value: 0 } },
    vertexShader: `varying vec2 vUv;void main(){vUv=uv;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
    fragmentShader: `uniform sampler2D map;uniform float alpha,spin;uniform vec3 tint;varying vec2 vUv;
      void main(){vec2 d=vUv-.5;float c=cos(spin),s=sin(spin);vec2 u=vec2(c*d.x-s*d.y,s*d.x+c*d.y)+.5;
        float m=texture2D(map,u).r;gl_FragColor=vec4(tint*m*alpha,1.);}`,
  });
  const glowMat = new T.ShaderMaterial({ ...common, blending: T.AdditiveBlending, uniforms: { alpha: { value: 1 } },
    vertexShader: `varying vec2 vUv;void main(){vUv=uv;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
    fragmentShader: `uniform float alpha;varying vec2 vUv;void main(){float r=length(vUv-.5)*2.;float g=pow(clamp(1.-r,0.,1.),2.2);
      float core=pow(clamp(1.-r*2.6,0.,1.),2.);gl_FragColor=vec4((vec3(.20,.12,.85)*g*.5+vec3(.75,.55,1.)*core*.5)*alpha,1.);}`,
  });
  const timerMat = new T.ShaderMaterial({ ...common, depthTest: false, uniforms: { frac: { value: 1 }, alpha: { value: 1 } },
    vertexShader: `varying vec2 vUv;void main(){vUv=uv;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
    fragmentShader: `uniform float frac,alpha;varying vec2 vUv;void main(){float fill=step(vUv.x,frac);
      vec3 c=mix(vec3(0.),vec3(.62,.45,1.),fill);gl_FragColor=vec4(c,mix(.7,1.,fill)*alpha);}`,
  });
  // Screen edge while the shield is up: thin violet hex-ish band on the left/right/bottom edges, a brighter pulse when
  // it forms / refreshes and a white-violet flash when it breaks. Premultiplied; the centre is discarded first (cheap).
  const screenMat = new T.ShaderMaterial({ ...common, depthTest: false, blending: T.CustomBlending, blendSrc: T.OneFactor, blendDst: T.OneMinusSrcAlphaFactor,
    uniforms: { shield: { value: 0 }, form: { value: 0 }, brk: { value: 0 }, time: { value: 0 }, aspect: { value: 1.78 } },
    vertexShader: `varying vec2 vUv;void main(){vUv=uv;gl_Position=vec4(position.xy,0.,1.);}`,
    fragmentShader: `uniform float shield,form,brk,time,aspect;varying vec2 vUv;
      void main(){vec2 d=(vUv-.5)*2.;float e=max(abs(d.x),abs(d.y)*.92);float r=length(d*vec2(1.,.9));if(e<.72&&r<.95)discard;
        vec2 w=d*vec2(aspect,1.)*9.;vec2 h=abs(fract(vec2(w.x+w.y*.577,w.y*1.155))-.5);float hex=smoothstep(.42,.5,max(h.x,h.y));
        float edge=smoothstep(.78,1.,e);float band=edge*(.35+.65*hex);
        float pulse=.85+.15*sin(time*4.);vec3 col=vec3(.42,.26,1.);
        vec3 rgb=col*band*.3*shield*pulse+vec3(.75,.6,1.)*band*.55*form+(vec3(.8,.7,1.)*edge*.35+vec3(1.,.9,1.)*band*.5)*brk;
        float a=band*.13*shield+band*.2*form+edge*.3*brk;gl_FragColor=vec4(rgb,clamp(a,0.,.8));}`,
  });
  const screenQuad = new T.Mesh(new T.PlaneGeometry(2, 2), screenMat); screenQuad.frustumCulled = false; screenScene.add(screenQuad);
  const quad = new T.PlaneGeometry(1, 1), sphere = new T.SphereGeometry(ORB_R, 24, 16);

  async function load() {
    loading = true;
    try {
      const tex = async (name, wrap) => {
        const r = await fetch(new URL(name, ROOT)); if (!r.ok) throw Error(name + ' ' + r.status);
        const t = new T.Texture(await createImageBitmap(await r.blob(), { imageOrientation: 'flipY' }));
        t.colorSpace = T.NoColorSpace; if (wrap) t.wrapS = t.wrapT = T.RepeatWrapping; t.needsUpdate = true; return t;
      };
      [frameTex, shapesTex, glowTex] = await Promise.all([tex('orb-frame.png'), tex('orb-shapes.png', true), tex('break-glow.png')]);
      coreMat.uniforms.map.value = shapesTex;
      ready = true;
    } catch (e) { failed = true; console.warn('Iso FX:', e); }
  }

  function makeOrb(o) {
    const g = new T.Group(), seed = (o.id * 2.39) % 6.28;
    const core = new T.Mesh(sphere, coreMat.clone()); core.material.uniforms.map.value = shapesTex;
    const frame = new T.Mesh(quad, spriteMat(FRAME_TINT)); frame.material.uniforms.map.value = frameTex; frame.scale.setScalar(FRAME);
    const glow = new T.Mesh(quad, glowMat.clone()); glow.scale.setScalar(GLOW); glow.renderOrder = -1;
    const flash = new T.Mesh(quad, spriteMat(HOT)); flash.material.uniforms.map.value = glowTex; flash.visible = false;
    const timer = new T.Mesh(quad, timerMat.clone()); timer.scale.set(BAR_W, BAR_H, 1); timer.position.y = BAR_Y; timer.renderOrder = 10;
    g.add(glow, core, frame, flash, timer); scene.add(g);
    return { id: o.id, x: o.x, y: o.y, z: o.z, born: now, expireAt: now + (o.seconds ?? ORB_LIFE), seed, group: g, core, frame, glow, flash, timer };
  }
  function drop(orb) { scene.remove(orb.group); orb.group.traverse(m => { if (m.material) m.material.dispose(); }); }
  const face = (m, camera) => m.quaternion.copy(camera.quaternion);

  function updateOrb(orb, camera, scale, alpha) {
    const t = now - orb.born, grow = Math.min(1, t / BIRTH), s = scale * (.4 + .6 * (1 - (1 - grow) ** 3));
    orb.group.position.set(orb.x, orb.y + Math.sin(now * 2 + orb.seed) * .015, orb.z);
    orb.core.scale.setScalar(s); orb.core.material.uniforms.time.value = now; orb.core.material.uniforms.alpha.value = alpha;
    face(orb.frame, camera); orb.frame.scale.setScalar(FRAME * s); orb.frame.material.uniforms.spin.value = now * .1 * Math.PI * 2 + orb.seed;
    orb.frame.material.uniforms.alpha.value = alpha * .75;
    face(orb.glow, camera); orb.glow.scale.setScalar(GLOW * s); orb.glow.material.uniforms.alpha.value = alpha;
    if (t < BIRTH) { const u = t / BIRTH; orb.flash.visible = true; face(orb.flash, camera); orb.flash.scale.setScalar(.3 + 1.2 * u); orb.flash.material.uniforms.alpha.value = (1 - u) ** 2; }
    else orb.flash.visible = false;
    if (orb.timer.visible) {
      face(orb.timer, camera); orb.timer.position.y = BAR_Y - Math.sin(now * 2 + orb.seed) * .015;
      orb.timer.material.uniforms.frac.value = Math.max(0, Math.min(1, (orb.expireAt - now) / ORB_LIFE));
    }
  }

  function warm(renderer, camera) {
    const keep = makeOrb({ id: 0, x: 0, y: -1e4, z: 0 }); keep.flash.visible = true;
    if (renderer.compileAsync) { renderer.compileAsync(scene, camera).catch(() => {}); renderer.compileAsync(screenScene, screenCam).catch(() => {}); }
    else { renderer.compile(scene, camera); renderer.compile(screenScene, screenCam); }
    keep.group.visible = false;
  }

  return {
    // data: snapshot.iso (sim), seconds: view clock (tick seconds, same clock as data.*At).
    apply(data, camera, seconds) {
      if (!ready && !failed && !loading && data) load();
      if (seconds < lastSeconds - .05) { for (const o of live.values()) drop(o); live.clear(); for (const e of exits.splice(0)) drop(e.orb); }
      lastSeconds = seconds; now = seconds; state = data;
      if (!ready) return;
      const seen = new Set();
      for (const o of data?.orbs ?? []) { seen.add(o.id); const orb = live.get(o.id); if (!orb) live.set(o.id, makeOrb(o)); else orb.expireAt = seconds + o.seconds; }
      for (const [id, orb] of live) if (!seen.has(id)) {
        live.delete(id); orb.timer.visible = false;
        // Popped (the shield formed from it this tick) or timed out.
        const popped = data && data.shieldAt != null && Math.abs(seconds - data.shieldAt) < .2;
        exits.push({ orb, at: seconds, popped, life: popped ? POP : TIMEOUT });
      }
    },
    render(renderer, camera) {
      if (!ready || !state && !live.size && !exits.length) return;
      camera.updateMatrixWorld?.(); eye.setFromMatrixPosition(camera.matrixWorld);
      if (!warmed) { warmed = true; try { warm(renderer, camera); } catch (e) { console.warn('Iso FX warm:', e); } }
      for (const orb of live.values()) updateOrb(orb, camera, 1, 1);
      for (let i = exits.length - 1; i >= 0; i--) {
        const e = exits[i], u = (now - e.at) / e.life;
        if (u >= 1 || u < 0) { drop(e.orb); exits.splice(i, 1); continue; }
        if (e.popped) { // burst: the sphere swells and fades, the frame flies outward (x1.35 -> 2.6), hot flare
          updateOrb(e.orb, camera, 1 + .5 * u, (1 - u) ** 2);
          e.orb.frame.scale.setScalar(FRAME * (1.35 + 1.25 * u)); e.orb.frame.material.uniforms.alpha.value = (1 - u) * 1.4;
          const f = e.orb.flash; f.visible = true; face(f, camera); f.scale.setScalar(.5 + 2.2 * u); f.material.uniforms.alpha.value = (1 - u) ** 1.5 * 1.6;
        } else updateOrb(e.orb, camera, Math.max(.05, 1 - u * u), 1 - u);
      }
      const auto = renderer.autoClear; renderer.autoClear = false;
      try {
        if (live.size || exits.length) renderer.render(scene, camera);
        const s = state, since = at => at == null ? 1e9 : now - at;
        const shield = s?.shield ? 1 : 0, formT = since(s?.shieldAt), brkT = since(s?.breakAt);
        const form = formT >= 0 && formT < .45 ? (1 - formT / .45) ** 2 : 0, brk = brkT >= 0 && brkT < .35 ? (1 - brkT / .35) ** 2 : 0;
        if (shield + form + brk > .001) {
          const u = screenMat.uniforms; u.shield.value = shield; u.form.value = form; u.brk.value = brk; u.time.value = now;
          const sz = renderer.getSize?.(size2); u.aspect.value = sz && sz.y ? sz.x / sz.y : 1.78;
          renderer.render(screenScene, screenCam);
        }
      } finally { renderer.autoClear = auto; }
    },
    stats: () => ({ ready, failed, orbs: live.size, exits: exits.length }),
    dispose() { for (const o of live.values()) drop(o); live.clear(); for (const e of exits.splice(0)) drop(e.orb); frameTex?.dispose(); shapesTex?.dispose(); glowTex?.dispose(); },
  };
}

// ISO ULT arena (iso-duel-v1): hide the Kill Contract covers once the sim says they dropped (snapshot.isoDuel.dropped,
// dropIds = their block ids), show them again when a new duel starts. Touches the scene only when that flips.
let arenaShown = true, arenaLook = null, botShield = null;
// snap / prev / alpha (iso-bot-shield-v1): the sim snapshot, the one before it and the render blend, for the bot's shield.
export function isoArenaSync(duel, scene, snap, prev, alpha) {
  if (globalThis.__isoDuelTrace) { const b = snap?.actors?.find((a) => a.alive); globalThis.__isoDuelTrace.push([performance.now(), snap?.tick ?? -1, b ? +(b.position.x + b.offset.x).toFixed(3) : null, b ? +(b.position.z + b.offset.z).toFixed(3) : null, +(alpha ?? -1).toFixed(3), prev?.tick ?? -1]); }
  // copycat-reyna-iso-v1: Studio copycats replaying an Iso cast carry the same shield (actor.isoShield) outside the duel too.
  const cc = !duel && !!snap?.actors?.some((a) => a.isoShield === 1 || (a.isoShield === 0 && a.behavior?.replay));
  if (duel || botShield || cc) (botShield ??= createIsoBotShield()).update((!!duel || cc) && !!scene, scene, performance.now() / 1000, snap, prev, alpha);
  if (duel || arenaLook) (arenaLook ??= createIsoArena()).update(!!duel && !!scene, scene, performance.now() / 1000, duel);
  // iso-arena-v2: the crystal covers (iso-arena.mjs) draw and dissolve the covers; the grey walls stay hidden while it's ready
  if (arenaLook?.stats().ready) return;
  if (!duel || !scene || !duel.dropIds?.length) return;
  const show = !duel.dropped;
  if (show === arenaShown) return;
  arenaShown = show;
  const ids = new Set(duel.dropIds);
  scene.traverse(o => { if (o.userData && ids.has(o.userData.blockId)) o.visible = show; });
}
