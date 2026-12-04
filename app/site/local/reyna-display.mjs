// Reyna world VFX (26 Nov 2026, reyna-fx-v1): soul orbs, the Devour beam and the Dismiss / Devour screen
// tint (Empress removed 26 Nov 2026), drawn into the game's renderer after the world (OkAdunfX world overlay, like the Blade Storm trails).
// Runs where the game runs (the worker in Worker mode). The HUD lives on the main window in reyna-hud.mjs; the DOM
// HUD that used to be here was built inside the worker's fake DOM and never showed.
//
// Reconstruction for Three.js of the game's Cascade systems (they don't run outside Unreal), using their meshes,
// colours and timings from exports/auto/reyna-devour-dismiss/.../Characters/Vampire/S0/VFX:
//  - Passive/Vampire_Corpse_Orb: core mesh Vampire_Orb (Vampire_Corpse_Orb_Inst: colour 18001A -> 340040,
//    Fresnel rim FF92E7 x30 pow 5, scrolling noise), two radial tar discs Vampire_EyeTopCylinder at size 2.5 and 4
//    (TarGlide_Radial: 18011A / 200026), a dark glow plane behind (size 11), flare pulses from Vampire_Orb_Flare
//    (8/s, 0.25 s life, growing ~9.7x), and a 0.2 s birth flash growing 18x.
//  - Ability_Q/Vampire_Q_Beam: tendril from the orb to the left hand (Q_Beam_B_Inst1: 1D0046 base, FF38BD highlight,
//    scrolling flow toward the hand).
//  - Ability_E/Vampire_E_Active_Screen: screen shell tinted (1, 0, .5) x3 at alpha .8 -> a magenta vignette while
//    Dismiss lasts. Devour gets a faint edge tint (Q Hud).
// The noise is procedural (the scrolling noise textures came from other agents' folders and were not exported).
import * as T from '/studio/vendor/three.module.js';

const ROOT = new URL('./reyna-fx/', import.meta.url);
const ORB_RADIUS = .229;              // Vampire_Orb mesh radius at size 1 (m)
const HAND = new T.Vector3(-.14, -.12, -.34); // left hand in camera space during Devour (FP_Vampire_S0_Q_Activate)
const PULSE_RATE = 8, PULSE_LIFE = .25, PULSE_GROW = 9.655, PULSE_SIZE = .08;
const BIRTH_LIFE = .2, BIRTH_SIZE = .06, BIRTH_GROW = 18;
const EXIT_LIFE = .22;
// Orb timer: GameObject_Vampire_Q_Heal_HealPool_High's WidgetComponent (Widget_Vampire_OrbTimer): a ProgressBar,
// draw size 50 x 7 (cm, world space) 46 cm below the orb, black background, fill FF4BFF, material
// OrbTimerbarWidget_Inst = Widget3DPassThroughDisableDepth (drawn through walls). Orb life 3 s (reynaTuning.orbSeconds).
const ORB_LIFE = 3, BAR_W = .5, BAR_H = .07, BAR_Y = -.46;
// Expiry: Vampire_Corpse_Orb_Outro emitters live 0.2-0.5 s; reconstructed as a collapse with a magenta flash.
const EXPIRE_LIFE = .35;

const noiseGLSL = `
float h31(vec3 p){p=fract(p*.1031);p+=dot(p,p.zyx+31.32);return fract((p.x+p.y)*p.z);}
float vnoise(vec3 p){vec3 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
 return mix(mix(mix(h31(i),h31(i+vec3(1,0,0)),f.x),mix(h31(i+vec3(0,1,0)),h31(i+vec3(1,1,0)),f.x),f.y),
            mix(mix(h31(i+vec3(0,0,1)),h31(i+vec3(1,0,1)),f.x),mix(h31(i+vec3(0,1,1)),h31(i+vec3(1,1,1)),f.x),f.y),f.z);}
float fbm(vec3 p){return .55*vnoise(p)+.3*vnoise(p*2.1)+.15*vnoise(p*4.3);}
float fbm2(vec3 p){return .65*vnoise(p)+.35*vnoise(p*2.1);}`;

function geometryFrom(entry) {
  const dec = (b64, Type) => { const bin = atob(b64), u8 = new Uint8Array(bin.length); for (let i = 0; i < bin.length; i++) u8[i] = bin.charCodeAt(i); return new Type(u8.buffer); };
  const g = new T.BufferGeometry();
  g.setAttribute('position', new T.BufferAttribute(dec(entry.position, Float32Array), 3));
  g.setAttribute('normal', new T.BufferAttribute(dec(entry.normal, Float32Array), 3));
  g.setAttribute('uv', new T.BufferAttribute(dec(entry.uv, Float32Array), 2));
  g.setIndex(new T.BufferAttribute(dec(entry.index, Uint16Array), 1));
  g.computeBoundingSphere();
  return g;
}

export function createReynaDisplay() {
  const scene = new T.Scene(), screenScene = new T.Scene(), screenCam = new T.OrthographicCamera(-1, 1, 1, -1, 0, 1);
  const common = { transparent: true, depthWrite: false, toneMapped: false };
  let ready = false, failed = false, flareTex = null, orbGeo = null, discGeo = null;
  let state = null, now = 0, lastSeconds = -1;
  const live = new Map();      // orb id -> { born, x, y, z, seed, group, ... }
  const exits = [];            // { group, at, from, to (hand or null), base }
  const tmp = new T.Vector3(), tmp2 = new T.Vector3(), tmp3 = new T.Vector3(), eye = new T.Vector3(), q = new T.Quaternion(), bM = new T.Vector3(), size2 = new T.Vector2();
  let warmed = false;

  // --- materials -----------------------------------------------------------------------------------------
  const orbMat = new T.ShaderMaterial({ ...common, transparent: false, depthWrite: true,
    uniforms: { time: { value: 0 }, seed: { value: 0 }, fade: { value: 1 } },
    vertexShader: `uniform float time,seed;varying vec3 vN,vV,vP;${noiseGLSL}
      void main(){vec3 p=position;float w=vnoise(p*9.+vec3(0.,time*1.6,seed));p+=normal*(w-.5)*.05;
        vec4 mv=modelViewMatrix*vec4(p,1.);vN=normalize(normalMatrix*normal);vV=normalize(-mv.xyz);vP=p;gl_Position=projectionMatrix*mv;}`,
    fragmentShader: `uniform float time,seed,fade;varying vec3 vN,vV,vP;${noiseGLSL}
      void main(){float tear=fbm2(vP*14.+vec3(time*.2,time*.5,seed));if(tear<.33*(1.-fade)+.06)discard;
        float n=vnoise(vP*7.+vec3(-time*.2,-time*.2,seed));vec3 base=mix(vec3(.03,0.,.05),vec3(.16,0.,.26),clamp(n*1.6,0.,1.));
        float vein=smoothstep(.04,0.,abs(fbm2(vP*11.+vec3(seed,time*.4,0.))-.5));
        float facing=clamp(dot(normalize(vN),normalize(vV)),0.,1.);
        float fr=pow(1.-facing,3.);
        vec3 c=base+vec3(1.,.18,.75)*vein*(.6+.4*sin(time*3.+seed))+vec3(1.,.42,.88)*min(fr*3.,1.6)+vec3(.9,.3,1.)*pow(facing,8.)*.35;
        gl_FragColor=vec4(c*fade,1.);}`,
  });
  const discMat = new T.ShaderMaterial({ ...common, side: T.DoubleSide,
    uniforms: { time: { value: 0 }, seed: { value: 0 }, alpha: { value: 1 }, col: { value: new T.Color(.009293, .000501, .010417) }, colB: { value: new T.Color(.014413, 0, .02) } },
    vertexShader: `varying vec2 vUv;void main(){vUv=uv;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
    fragmentShader: `uniform float time,seed,alpha;uniform vec3 col,colB;varying vec2 vUv;${noiseGLSL}
      void main(){vec2 d=vUv-.5;float r=length(d)*2.,a=atan(d.y,d.x);
        if(r>1.)discard;float streak=fbm2(vec3(a*2.5+seed,r*3.-time*.6,seed));float ramp=clamp(1.-r,0.,1.);
        float o=smoothstep(.35,.75,streak)*ramp*ramp*alpha;float hi=smoothstep(.62,.8,streak)*ramp;
        gl_FragColor=vec4(mix(mix(col,colB,streak),vec3(.7,.04,.55),hi*.7),o*.9);}`,
  });
  const glowMat = new T.ShaderMaterial({ ...common, depthTest: true, blending: T.AdditiveBlending,
    uniforms: { alpha: { value: 1 } },
    vertexShader: `varying vec2 vUv;void main(){vUv=uv;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
    fragmentShader: `uniform float alpha;varying vec2 vUv;void main(){float r=length(vUv-.5)*2.;float g=pow(clamp(1.-r,0.,1.),2.);
      float core=pow(clamp(1.-r*2.2,0.,1.),2.);
      gl_FragColor=vec4((vec3(.55,.04,.45)*g*.55+vec3(1.,.35,.85)*core*.5)*alpha,1.);}`,
  });
  const timerMat = new T.ShaderMaterial({ ...common, depthTest: false,
    uniforms: { frac: { value: 1 }, alpha: { value: 1 } },
    vertexShader: `varying vec2 vUv;void main(){vUv=uv;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
    fragmentShader: `uniform float frac,alpha;varying vec2 vUv;
      void main(){float fill=step(vUv.x,frac);float tip=smoothstep(.06,0.,abs(vUv.x-frac))*fill;
        vec3 c=mix(vec3(0.),vec3(1.,.294,1.),fill)+vec3(.4,.2,.4)*tip;gl_FragColor=vec4(c,mix(.7,1.,fill)*alpha);}`,
  });
  const flareMat = () => new T.ShaderMaterial({ ...common, blending: T.AdditiveBlending,
    uniforms: { map: { value: flareTex }, alpha: { value: 1 }, tint: { value: new T.Color(1, .22, .78) } },
    vertexShader: `varying vec2 vUv;void main(){vUv=uv;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
    fragmentShader: `uniform sampler2D map;uniform float alpha;uniform vec3 tint;varying vec2 vUv;
      void main(){float m=texture2D(map,vUv).r;gl_FragColor=vec4(tint*m*alpha*1.6,1.);}`,
  });
  // Devour tendril: three twisting strands (dark violet edges, hot pink core, bright pulses flowing to the hand)
  // over one wide additive glow ribbon. uv.x runs orb -> hand, uv.y across the ribbon.
  const beamMat = new T.ShaderMaterial({ ...common, side: T.DoubleSide,
    uniforms: { time: { value: 0 }, alpha: { value: 1 }, len: { value: 1 } },
    vertexShader: `attribute float strand;varying vec2 vUv;varying float vS;void main(){vUv=uv;vS=strand;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
    fragmentShader: `uniform float time,alpha,len;varying vec2 vUv;varying float vS;${noiseGLSL}
      void main(){float across=abs(vUv.y-.5)*2.;float flow=fbm2(vec3(vUv.x*len*4.-time*5.,vUv.y*2.,vS*3.7+time*.5));
        float core=pow(clamp(1.-across,0.,1.),1.3);float hot=pow(clamp(1.-across*1.6,0.,1.),2.);
        float blob=smoothstep(.78,1.,fract(vUv.x*len*1.3-time*2.4+vS*.33));
        float ends=smoothstep(0.,.05,vUv.x)*smoothstep(1.,.9,vUv.x);
        vec3 c=mix(vec3(.10,0.,.20),vec3(1.,.16,.72),hot*(.55+.6*flow));c=mix(c,vec3(1.,.75,.95),hot*blob*.8);
        float o=clamp(core*(.65+.5*flow)+blob*hot,0.,1.)*ends*alpha;gl_FragColor=vec4(c,o);}`,
  });
  const beamGlowMat = new T.ShaderMaterial({ ...common, side: T.DoubleSide, blending: T.AdditiveBlending,
    uniforms: { time: { value: 0 }, alpha: { value: 1 }, len: { value: 1 } },
    vertexShader: `varying vec2 vUv;void main(){vUv=uv;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
    fragmentShader: `uniform float time,alpha,len;varying vec2 vUv;${noiseGLSL}
      void main(){float across=abs(vUv.y-.5)*2.;float g=pow(clamp(1.-across,0.,1.),2.2);
        float flow=.7+.5*vnoise(vec3(vUv.x*len*2.-time*3.,0.,time*.4));
        float ends=smoothstep(0.,.08,vUv.x)*smoothstep(1.,.85,vUv.x);
        gl_FragColor=vec4(vec3(.75,.05,.55)*g*flow*ends*alpha*.6,1.);}`,
  });
  // Premultiplied output (One, OneMinusSrcAlpha): alpha darkens the scene, rgb adds light. The centre stays almost
  // clear; the edges get a dark violet smoke vignette with thin glowing magenta wisps along its inner border.
  const screenMat = new T.ShaderMaterial({ ...common, depthTest: false,
    blending: T.CustomBlending, blendSrc: T.OneFactor, blendDst: T.OneMinusSrcAlphaFactor,
    uniforms: { dismiss: { value: 0 }, devour: { value: 0 }, time: { value: 0 }, aspect: { value: 1.78 } },
    vertexShader: `varying vec2 vUv;void main(){vUv=uv;gl_Position=vec4(position.xy,0.,1.);}`,
    // Cost: the clear centre (r < .42, about half the screen) is discarded before any noise; two noise lookups elsewhere.
    fragmentShader: `uniform float dismiss,devour,time,aspect;varying vec2 vUv;${noiseGLSL}
      void main(){vec2 d=(vUv-.5)*2.;float r=length(d*vec2(1.,.92));if(r<.42)discard;vec2 w=d*vec2(aspect,1.);
        float n=fbm2(vec3(w*1.6,time*.35));float rr=r+(n-.5)*.38;
        float dark=smoothstep(.62,1.38,rr);dark*=dark*(3.-2.*dark);
        float ang=atan(d.y,d.x);float streak=vnoise(vec3(cos(ang)*5.,sin(ang)*5.,r*2.5-time*.9));
        float band=exp(-pow((rr-.92)/.03,2.))*smoothstep(.55,.75,streak);
        vec3 rgb=vec3(.75,.04,.55)*band*.22*dismiss*(.85+.15*sin(time*6.))+vec3(.06,0.,.09)*dark*dismiss;
        float a=dismiss*.78*dark;
        float eq=smoothstep(.75,1.4,rr);
        rgb+=vec3(.9,.12,.6)*eq*devour*.28*(.75+.25*sin(time*9.));a+=devour*.12*eq;
        gl_FragColor=vec4(rgb,clamp(a,0.,.92));}`,
  });
  const screenQuad = new T.Mesh(new T.PlaneGeometry(2, 2), screenMat); screenQuad.frustumCulled = false; screenScene.add(screenQuad);
  const quad = new T.PlaneGeometry(1, 1);
  const SEG = 40, STRANDS = 3;
  function ribbonGeo(strands) {
    const g = new T.BufferGeometry(), n = strands * (SEG + 1) * 2;
    g.setAttribute('position', new T.BufferAttribute(new Float32Array(n * 3), 3).setUsage(T.DynamicDrawUsage));
    const uv = new Float32Array(n * 2), st = new Float32Array(n), idx = [];
    for (let s = 0; s < strands; s++) for (let i = 0; i <= SEG; i++) {
      const v = (s * (SEG + 1) + i) * 2;
      uv.set([i / SEG, 0, i / SEG, 1], v * 2); st[v] = st[v + 1] = s;
      if (i < SEG) idx.push(v, v + 1, v + 2, v + 2, v + 1, v + 3);
    }
    g.setAttribute('uv', new T.BufferAttribute(uv, 2)); g.setAttribute('strand', new T.BufferAttribute(st, 1)); g.setIndex(idx);
    return g;
  }
  const beamGeo = ribbonGeo(STRANDS), glowGeo = ribbonGeo(1);
  const beamGlow = new T.Mesh(glowGeo, beamGlowMat); beamGlow.frustumCulled = false; beamGlow.visible = false; beamGlow.renderOrder = 1; scene.add(beamGlow);
  const beam = new T.Mesh(beamGeo, beamMat); beam.frustumCulled = false; beam.visible = false; beam.renderOrder = 2; scene.add(beam);
  const bA = new T.Vector3(), bB = new T.Vector3(), bC = new T.Vector3(), bP = new T.Vector3(), bT = new T.Vector3(), bS = new T.Vector3(), bN1 = new T.Vector3(), bN2 = new T.Vector3();
  // Fills one ribbon along a quadratic curve a -> c -> b. off(u) = strand offset radius, half(u) = half width.
  function fillRibbon(arr, base, a, c, b, phase, radius, half) {
    for (let i = 0; i <= SEG; i++) {
      const u = i / SEG, iu = 1 - u;
      bP.set(0, 0, 0).addScaledVector(a, iu * iu).addScaledVector(c, 2 * iu * u).addScaledVector(b, u * u);
      bT.copy(c).sub(a).multiplyScalar(2 * iu).addScaledVector(bB.copy(b).sub(c), 2 * u).normalize();
      bN1.copy(eye).sub(bP).cross(bT).normalize(); bN2.crossVectors(bT, bN1);
      const env = Math.pow(Math.sin(Math.PI * Math.min(1, u * 1.15)), .8), ang = phase + u * 7 - now * 6;
      if (radius) bP.addScaledVector(bN1, Math.cos(ang) * radius * env).addScaledVector(bN2, Math.sin(ang) * radius * env);
      bS.copy(eye).sub(bP).cross(bT).normalize().multiplyScalar(half(u));
      const v = (base + i * 2) * 3;
      arr[v] = bP.x + bS.x; arr[v + 1] = bP.y + bS.y; arr[v + 2] = bP.z + bS.z;
      arr[v + 3] = bP.x - bS.x; arr[v + 4] = bP.y - bS.y; arr[v + 5] = bP.z - bS.z;
    }
  }
  async function load() {
    try {
      const [meshes, png] = await Promise.all([
        fetch(new URL('meshes.json', ROOT)).then(r => { if (!r.ok) throw Error('meshes ' + r.status); return r.json(); }),
        fetch(new URL('orb-flare.png', ROOT)).then(r => { if (!r.ok) throw Error('flare ' + r.status); return r.blob(); }),
      ]);
      const bmp = await createImageBitmap(png, { imageOrientation: 'flipY' });
      flareTex = new T.Texture(bmp); flareTex.needsUpdate = true; flareTex.colorSpace = T.NoColorSpace;
      orbGeo = geometryFrom(meshes.orb); discGeo = geometryFrom(meshes.disc);
      ready = true;
    } catch (e) { failed = true; console.warn('Reyna FX:', e); }
  }

  function makeOrb(o) {
    const g = new T.Group(), seed = (o.id * 7.31) % 17;
    const core = new T.Mesh(orbGeo, orbMat.clone()); core.material.uniforms.seed.value = seed;
    const glow = new T.Mesh(quad, glowMat.clone()); glow.scale.setScalar(2.2); glow.renderOrder = -1;
    const discA = new T.Mesh(discGeo, discMat.clone()), discB = new T.Mesh(discGeo, discMat.clone());
    discA.material.uniforms.seed.value = seed; discB.material.uniforms.seed.value = seed + 3.7;
    discB.material.uniforms.col.value.setRGB(.0144, 0, .02);
    discA.scale.setScalar(2.5); discB.scale.setScalar(4); // Cascade sizes; disc is 0.147 m radius at size 1
    const pulses = Array.from({ length: 3 }, () => { const m = new T.Mesh(quad, flareMat()); m.visible = false; g.add(m); return m; });
    const birth = new T.Mesh(quad, flareMat()); birth.material.uniforms.tint.value.setRGB(1, .45, .9);
    const timer = new T.Mesh(quad, timerMat.clone()); timer.scale.set(BAR_W, BAR_H, 1); timer.position.y = BAR_Y; timer.renderOrder = 10;
    g.add(glow, discB, discA, core, birth, timer);
    scene.add(g);
    return { id: o.id, born: now, x: o.x, y: o.y, z: o.z, expireAt: now + (o.seconds ?? ORB_LIFE), seed, group: g, core, glow, discA, discB, pulses, birth, timer };
  }
  function dropOrb(orb) { scene.remove(orb.group); orb.group.traverse(m => { if (m.material) m.material.dispose(); }); }

  // One hidden orb is kept (never disposed) so its shader programs stay cached; compileAsync where available so
  // the compile does not stall a frame.
  function warm(renderer, camera) {
    const keep = makeOrb({ id: 0, x: 0, y: -1e4, z: 0 });
    keep.group.traverse(m => { m.visible = true; });
    beam.visible = beamGlow.visible = true;
    const both = () => { keep.group.visible = false; beam.visible = beamGlow.visible = false; };
    if (renderer.compileAsync) { renderer.compileAsync(scene, camera).catch(() => {}); renderer.compileAsync(screenScene, screenCam).catch(() => {}); }
    else { renderer.compile(scene, camera); renderer.compile(screenScene, screenCam); }
    both();
  }
  const handWorld = (camera, out) => out.copy(HAND).applyMatrix4(camera.matrixWorld);
  function billboard(mesh, camera) { mesh.quaternion.copy(camera.quaternion); }
  function discFace(mesh, camera, spin) { // disc lies in the YZ plane (normal +X): turn +X to the camera, spin around it
    mesh.quaternion.setFromUnitVectors(tmp.set(1, 0, 0), tmp2.copy(eye).sub(mesh.getWorldPosition(tmp3)).normalize());
    mesh.quaternion.multiply(q.setFromAxisAngle(tmp.set(1, 0, 0), spin));
  }

  function updateOrb(orb, camera, scale, alpha) {
    const t = now - orb.born;
    orb.group.position.set(orb.x, orb.y + Math.sin(now * 1.7 + orb.seed) * .02, orb.z);
    orb.group.scale.setScalar(scale);
    orb.core.material.uniforms.time.value = now; orb.core.material.uniforms.fade.value = alpha;
    orb.core.quaternion.setFromAxisAngle(tmp.set(0, 1, 0), now * .3 * Math.PI * 2 / 3);
    for (const d of [orb.discA, orb.discB]) { d.material.uniforms.time.value = now; d.material.uniforms.alpha.value = alpha; }
    discFace(orb.discA, camera, now * .4); discFace(orb.discB, camera, -now * .25);
    billboard(orb.glow, camera); orb.glow.material.uniforms.alpha.value = alpha;
    // flare pulses: one every 1/8 s, each lives 0.25 s and grows ~9.7x while fading
    for (let k = 0; k < orb.pulses.length; k++) {
      const m = orb.pulses[k], age = ((t + k / PULSE_RATE) % (orb.pulses.length / PULSE_RATE));
      const vis = age < PULSE_LIFE && t > 0; m.visible = vis; if (!vis) continue;
      const u = age / PULSE_LIFE; billboard(m, camera);
      m.scale.setScalar(PULSE_SIZE * (1 + (PULSE_GROW - 1) * u) / scale);
      m.material.uniforms.alpha.value = alpha * (1 - u) * (1 - u) * .8;
    }
    const bu = t / BIRTH_LIFE; orb.birth.visible = bu < 1;
    if (bu < 1) { billboard(orb.birth, camera); orb.birth.scale.setScalar(BIRTH_SIZE * (1 + (BIRTH_GROW - 1) * bu)); orb.birth.material.uniforms.alpha.value = (1 - bu) ** 2; }
    if (orb.timer.visible) { // the bar does not bob with the orb
      billboard(orb.timer, camera); orb.timer.position.y = BAR_Y - Math.sin(now * 1.7 + orb.seed) * .02;
      orb.timer.material.uniforms.frac.value = Math.max(0, Math.min(1, (orb.expireAt - now) / ORB_LIFE));
    }
  }

  return {
    // data: snapshot.reyna (sim), camera: the game camera, seconds: view clock.
    apply(data, camera, seconds) {
      if (!ready) { if (!failed && data && !this.loading) { this.loading = true; load(); } }
      if (seconds < lastSeconds - .05) { for (const o of live.values()) dropOrb(o); live.clear(); for (const e of exits.splice(0)) dropOrb(e.orb); }
      lastSeconds = seconds; now = seconds; state = data;
      if (!ready) return;
      const seen = new Set();
      for (const o of data?.orbs ?? []) { seen.add(o.id); const orb = live.get(o.id); if (!orb) live.set(o.id, makeOrb(o)); else if (o.seconds != null) orb.expireAt = seconds + o.seconds; }
      for (const [id, orb] of live) if (!seen.has(id)) {
        live.delete(id);
        const arms = data?.arms, used = arms && [arms.devourAt, arms.dismissAt].some(a => a != null && Math.abs(seconds - a) < .2);
        orb.timer.visible = false;
        exits.push({ orb, at: seconds, toHand: !!used, life: used ? EXIT_LIFE : EXPIRE_LIFE, from: new T.Vector3(orb.x, orb.y, orb.z) });
      }
    },
    render(renderer, camera) {
      if (!ready || !state && !live.size && !exits.length) return;
      camera.updateMatrixWorld?.(); eye.setFromMatrixPosition(camera.matrixWorld);
      if (!warmed) { warmed = true; try { warm(renderer, camera); } catch (e) { console.warn('Reyna FX warm:', e); } }
      for (const orb of live.values()) updateOrb(orb, camera, 1, 1);
      for (let i = exits.length - 1; i >= 0; i--) {
        const e = exits[i], u = (now - e.at) / e.life;
        if (u >= 1 || u < 0) { dropOrb(e.orb); exits.splice(i, 1); continue; }
        if (e.toHand) { handWorld(camera, tmp2); e.orb.x = e.from.x + (tmp2.x - e.from.x) * u * u; e.orb.y = e.from.y + (tmp2.y - e.from.y) * u * u; e.orb.z = e.from.z + (tmp2.z - e.from.z) * u * u; }
        if (e.toHand) updateOrb(e.orb, camera, Math.max(.05, 1 - u), 1 - u);
        else { // expired: the orb collapses inward while a magenta flash grows and fades
          const k = 1 - u * u; updateOrb(e.orb, camera, Math.max(.05, k), k);
          const b = e.orb.birth; b.visible = true; billboard(b, camera);
          b.scale.setScalar(BIRTH_SIZE * (1 + 11 * u) / Math.max(.05, k)); b.material.uniforms.alpha.value = (1 - u) ** 1.5 * 1.2;
        }
      }
      // Devour beam: from the healing spot to the left hand while Devour heals
      const dv = state?.devour;
      beam.visible = beamGlow.visible = !!dv;
      if (dv) {
        bA.set(dv.x, dv.y, dv.z); handWorld(camera, bC);
        const len = bA.distanceTo(bC);
        // control point: lifted midpoint so the tendril arcs up out of the orb spot toward the hand
        const mid = bM.addVectors(bA, bC).multiplyScalar(.5); mid.y += Math.min(.12, len * .03);
        const strandHalf = u => .055 * (1 - u) + .018 * u, glowHalf = u => .22 * (1 - u) + .06 * u;
        const pos = beamGeo.attributes.position.array;
        for (let k = 0; k < STRANDS; k++) fillRibbon(pos, k * (SEG + 1) * 2, bA, mid, bC, k * Math.PI * 2 / STRANDS, .045, strandHalf);
        fillRibbon(glowGeo.attributes.position.array, 0, bA, mid, bC, 0, 0, glowHalf);
        beamGeo.attributes.position.needsUpdate = true; glowGeo.attributes.position.needsUpdate = true;
        const since = state.arms?.devourAt != null ? now - state.arms.devourAt : 1;
        const al = Math.min(1, since / .1) * Math.min(1, dv.seconds / .15);
        for (const m of [beamMat, beamGlowMat]) { m.uniforms.time.value = now; m.uniforms.len.value = len; m.uniforms.alpha.value = al; }
      }
      const autoClear = renderer.autoClear; renderer.autoClear = false;
      try {
        if (live.size || exits.length || beam.visible) renderer.render(scene, camera);
        // screen tint
        const arms = state?.arms, dis = state?.dismiss;
        const fadeIn = s => Math.min(1, Math.max(0, s / .08));
        const dismiss = dis && arms?.dismissAt != null ? fadeIn(now - arms.dismissAt) * Math.min(1, dis.seconds / .15) : 0;
        const devour = dv ? Math.min(1, dv.seconds / .2) : 0;
        if (dismiss + devour > .001) {
          const u = screenMat.uniforms; u.dismiss.value = dismiss; u.devour.value = devour; u.time.value = now;
          const size = renderer.getSize?.(size2); u.aspect.value = size && size.y ? size.x / size.y : 1.78;
          renderer.render(screenScene, screenCam);
        }
      } finally { renderer.autoClear = autoClear; }
    },
    stats: () => ({ ready, failed, orbs: live.size, exits: exits.length, beam: beam.visible }),
    dispose() { for (const o of live.values()) dropOrb(o); live.clear(); for (const e of exits.splice(0)) dropOrb(e.orb); flareTex?.dispose(); },
  };
}
