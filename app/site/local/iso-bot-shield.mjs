// ISO ULT: Iso's Double Tap shield on the duel bot, as the enemy sees it (28 Nov 2026, iso-bot-shield-v1).
// The bot already had the shield in the sim (first bullet -> isoBotShieldBreak, no damage) but nothing showed it.
// This draws it around the bot while actor.isoShield === 1, with the form, loop and break animations.
//
// Three.js reconstruction of the game's Cascade systems (exports/auto/iso-e-shield3p, packed by
// previews/iso/shield/build-shield.cjs into ./iso-shield3p/). Attached at the character's capsule centre
// (FXC_Sequoia_E_Shield -> SEQ_E_ShieldLoop_PS, ground at -97 cm). Sizes are the particle sizes x the mesh (cm -> m).
//  SEQ_E_ShieldLoop_PS (formed + loop; the INTRO emitters are the form animation):
//   MainRimINTRO  SEQ_E_Capsule_SM, SEQ_E_CapsuleRim_MI, size 60/50/47 (z x.95), 0.3 s, colour ramps up over life
//   MainRim       same, from 0.3 s, alpha .7      MainRimOL  SEQ_E_CapsuleOL_MAT, colour .81/.38/1, from 0.3 s
//     both carry ParticleModuleTeamColor: DefaultEnemyColor red (2,0,0 then 1,0,0) -> the rim / outline read red to enemies
//   FrameINTRO    SEQ_E_CapsuleFrame_SM, SEQ_E_FrameAll_MI (SEQ_E_FrameThin_TFX), 0.4 s, colour + alpha x1 -> ~1.7
//   FrameAll      same, from 0.4 s, alpha 1.1     (frame turns to face the camera around Z: MeshFaceCameraWithLockedAxis)
//   GroundBase    SEQ_E_CapsuleBottom_SM, SEQ_E_HexaFire_MI (HexaDissolve5 scroll V -.2, clouds alpha scroll V -.4), .25/.1/.53 x2
//   GroundDark    SEQ_E_CapsuleBottom_SM, SEQ_E_BaseStatic_MI (gradient, power 6), .008/.006/.052 x5
//   HexaFlow      SEQ_X_HexaflowerEnergy_SM at -97 cm, 1 / s, 2 s life, size 0 -> 12.5, colour .75/.52/1 x5, alpha .5 -> 0
//   Outer Hexa    same mesh, size 9, .13/.76/1 alpha .5, from 0.2 s
//   LightPillar   SEQ_X_MarkerLightPillar_SM at -97 cm, size 15/15/4 x1.2, enemy colour .26/.015/.086, alpha .25
//   Tris          SEQ_X_Radianite_MI (SEQ_X_GlowTriangle_TFX), 10 / s on a 40 cm ring at -70 cm, up 10-30 cm/s, 0.75-1 s
//  SEQ_E_ShieldBreak_PS (FXC_Sequoia_E_BreakFeedback): frame 0.1 s + rim 0.2 / 0.4 s grow x1.15-1.25 and rise 0.5-1 m/s
//   while fading, Flash (SEQ_E_ShieldGlow_MI capsule x1.3 -> 1.6, 0.1 s), 20 radianite shards after 0.15 s
//   (50 cm x 250 cm cylinder, 0.2-0.3 s, 1.22/.67/3 -> .08/.04/.42).
// Material graphs don't export: shading is a fresnel / texture reconstruction from the material-instance values.
import * as T from '/studio/vendor/three.module.js';

const ROOT = new URL('./iso-shield3p/', import.meta.url);
const CM = .01, CENTER = .97;                         // capsule centre above the feet (ground at -97 cm)
const SIZE = { x: 60, y: 47 * .95, z: 50 };            // glTF x / y(up) / z scale of the 1 cm capsule meshes
const FORM_RIM = .3, FORM_FRAME = .4;
const ENEMY = new T.Color(1, .08, .1);
const VS = `varying vec3 vN,vV,vW;varying vec2 vUv;varying float vY;
  void main(){vUv=uv;vY=position.y;vec4 w=modelMatrix*vec4(position,1.);vW=w.xyz;vec4 mv=viewMatrix*w;
    vN=normalize(normalMatrix*normal);vV=normalize(-mv.xyz);gl_Position=projectionMatrix*mv;}`;

function geometry(e) {
  const dec = (b64, Ty) => { const bin = atob(b64), u8 = new Uint8Array(bin.length); for (let i = 0; i < bin.length; i++) u8[i] = bin.charCodeAt(i); return new Ty(u8.buffer); };
  const g = new T.BufferGeometry();
  g.setAttribute('position', new T.BufferAttribute(dec(e.position, Float32Array), 3));
  g.setAttribute('normal', new T.BufferAttribute(dec(e.normal, Float32Array), 3));
  g.setAttribute('uv', new T.BufferAttribute(dec(e.uv, Float32Array), 2));
  g.setIndex(new T.BufferAttribute(dec(e.index, Uint16Array), 1));
  g.computeBoundingSphere();
  return g;
}

export function createIsoBotShield() {
  const group = new T.Group(); group.name = 'iso-bot-shield'; group.visible = false; globalThis.__isoBotShieldGroup = group; // debug / probes
  let ready = false, failed = false, loading = false, parent = null;
  const tex = {}, G = {};
  const add = { transparent: true, depthWrite: false, toneMapped: false, blending: T.AdditiveBlending };
  // one shield "instance" per bot that has it, plus break bursts that outlive the shield
  const shields = new Map(), bursts = [];
  let rng = 777; const rnd = () => (rng = (rng * 1664525 + 1013904223) >>> 0) / 4294967296;

  async function load() {
    loading = true;
    try {
      const meshes = await fetch(new URL('meshes.json', ROOT)).then((r) => { if (!r.ok) throw Error('meshes ' + r.status); return r.json(); });
      await Promise.all(['frame-thin', 'folding', 'hexa-dissolve', 'glow-triangle', 'break-glow', 'clouds'].map(async (n) => {
        const r = await fetch(new URL(n + '.png', ROOT)); if (!r.ok) throw Error(n + ' ' + r.status);
        const t = new T.Texture(await createImageBitmap(await r.blob(), { imageOrientation: 'flipY' }));
        t.wrapS = t.wrapT = T.RepeatWrapping; t.colorSpace = T.NoColorSpace; t.needsUpdate = true; tex[n] = t;
      }));
      for (const [k, v] of Object.entries(meshes)) G[k] = geometry(v);
      G.quad = new T.PlaneGeometry(1, 1);
      ready = true;
    } catch (e) { failed = true; console.warn('Iso bot shield:', e); }
  }

  // --- materials (one set per shield instance so each animates on its own) ---
  const rimMat = () => new T.ShaderMaterial({ ...add, side: T.DoubleSide,
    uniforms: { time: { value: 0 }, alpha: { value: 0 }, reveal: { value: 1 }, boost: { value: 1 }, fold: { value: tex.folding }, enemy: { value: ENEMY } },
    vertexShader: VS,
    // SEQ_E_CapsuleRim_MI: RimExponent 4, BaseReflect .43, ColorA 1.11/.78/2 (rim), ColorB .1/.15/1 (falloff), ColorC .07/.06/.33
    // (body), EdgeColor 1.17/1.46/3.73; DissolveMask = Seq_Template_Folding_Animation_T (the form reveal); V scroll .3.
    fragmentShader: `uniform float time,alpha,reveal,boost;uniform sampler2D fold;uniform vec3 enemy;varying vec3 vN,vV;varying vec2 vUv;
      void main(){float m=texture2D(fold,vUv*vec2(1.7,1.)).r;if(m>reveal*1.02)discard;
        float edge=smoothstep(reveal-.08,reveal,m)*step(reveal,.999);
        float ndv=abs(dot(normalize(vN),normalize(vV)));float f=1.-ndv;float rim=pow(f,4.);
        float tri=texture2D(fold,vUv*3.+vec2(.61,-time*.3)).r;
        vec3 body=vec3(.07,.06,.33)*(.55+.45*tri);
        vec3 c=body+mix(vec3(.1,.15,1.),vec3(1.11,.78,2.),rim)*(.427*f+rim*1.3);
        c=mix(c,c*.35+enemy*rim*1.6,.55);           // enemy team colour on the rim
        c+=vec3(1.17,1.46,3.73)*edge*.5;
        gl_FragColor=vec4(c*alpha*boost*.55,1.);}` });
  // SEQ_E_CapsuleOL_MAT: thin silhouette outline (particle colour .81/.38/1 -> enemy red)
  const olMat = () => new T.ShaderMaterial({ ...add, side: T.BackSide,
    uniforms: { alpha: { value: 0 }, enemy: { value: ENEMY } },
    vertexShader: VS,
    fragmentShader: `uniform float alpha;uniform vec3 enemy;varying vec3 vN,vV;
      void main(){float f=1.-abs(dot(normalize(vN),normalize(vV)));float l=smoothstep(.82,.97,f);
        gl_FragColor=vec4(mix(vec3(.81,.38,1.),enemy,.7)*l*alpha*1.4,1.);}` });
  // SEQ_E_FrameAll_MI: OpacityBig = SEQ_E_FrameThin_TFX (bracket strokes) x HardEdges, UV scale 1.7 / 1.5, offset -.7 / -.4
  const frameMat = () => new T.ShaderMaterial({ ...add, side: T.DoubleSide,
    uniforms: { alpha: { value: 0 }, map: { value: tex['frame-thin'] }, tint: { value: new T.Color(.62, .42, 1) } },
    vertexShader: VS,
    fragmentShader: `uniform float alpha;uniform sampler2D map;uniform vec3 tint;varying vec2 vUv;
      void main(){vec2 u=vUv*vec2(1.7,1.5)+vec2(-.7,-.4);float m=0.;
        if(u.x>0.&&u.x<1.&&u.y>0.&&u.y<1.)m=texture2D(map,u).r;
        vec2 u2=vec2(1.-vUv.x,vUv.y)*vec2(1.7,1.5)+vec2(-.7,-.4);if(u2.x>0.&&u2.x<1.&&u2.y>0.&&u2.y<1.)m=max(m,texture2D(map,u2).r);
        gl_FragColor=vec4((tint+vec3(.5,.45,.6)*m*m)*m*alpha,1.);}` });
  // SEQ_E_HexaFire_MI on the capsule bottom: hex dissolve emissive scrolling up, clouds alpha, fades out with height
  const fireMat = () => new T.ShaderMaterial({ ...add, side: T.DoubleSide,
    uniforms: { time: { value: 0 }, alpha: { value: 0 }, hex: { value: tex['hexa-dissolve'] }, cloud: { value: tex.clouds } },
    vertexShader: VS,
    fragmentShader: `uniform float time,alpha;uniform sampler2D hex,cloud;varying vec2 vUv;varying float vY;
      void main(){float h=clamp((vY+.023)/.022,0.,1.);
        float e=texture2D(hex,vec2(vUv.x*1.,vUv.y*.5-time*.2)).r;
        float a=texture2D(cloud,vec2(vUv.x*2.+.257,vUv.y-time*.4)).r;
        float k=clamp(e*.3+a*e*1.6,0.,1.5)*(1.-h)*(1.-h);
        gl_FragColor=vec4(vec3(.249,.095,.531)*2.*k*alpha*1.4,1.);}` });
  // SEQ_E_BaseStatic_MI: dark gradient at the bottom of the capsule (makes the shield read as a volume over the floor)
  const darkMat = () => new T.ShaderMaterial({ transparent: true, depthWrite: false, toneMapped: false, side: T.DoubleSide,
    uniforms: { alpha: { value: 0 } }, vertexShader: VS,
    fragmentShader: `uniform float alpha;varying float vY;void main(){float h=clamp((vY+.023)/.022,0.,1.);
      float g=pow(1.-h,6.);gl_FragColor=vec4(vec3(.04,.03,.26)*.6,g*.55*alpha);}` });
  const hexMat = (color) => new T.ShaderMaterial({ ...add, side: T.DoubleSide,
    uniforms: { alpha: { value: 0 }, color: { value: color } }, vertexShader: VS,
    fragmentShader: `uniform float alpha;uniform vec3 color;varying vec3 vN,vV;void main(){gl_FragColor=vec4(color*alpha,1.);}` });
  const pillarMat = () => new T.ShaderMaterial({ ...add, side: T.DoubleSide,
    uniforms: { alpha: { value: 0 } }, vertexShader: VS,
    fragmentShader: `uniform float alpha;varying float vY;void main(){float h=clamp(vY/.13,0.,1.);
      gl_FragColor=vec4(vec3(.26,.015,.086)*2.5*(1.-h)*alpha,1.);}` });
  const spriteMat = (map) => new T.ShaderMaterial({ ...add,
    uniforms: { map: { value: map }, color: { value: new T.Color() }, alpha: { value: 1 }, spin: { value: 0 } },
    vertexShader: `varying vec2 vUv;void main(){vUv=uv;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}`,
    fragmentShader: `uniform sampler2D map;uniform vec3 color;uniform float alpha,spin;varying vec2 vUv;
      void main(){vec2 d=vUv-.5;float c=cos(spin),s=sin(spin);vec2 u=vec2(c*d.x-s*d.y,s*d.x+c*d.y)+.5;
        float m=texture2D(map,clamp(u,0.,1.)).r;gl_FragColor=vec4(color*m*alpha,1.);}` });

  const flashMat = () => new T.ShaderMaterial({ ...add, side: T.DoubleSide, uniforms: { alpha: { value: 1 } }, vertexShader: VS,
    fragmentShader: `uniform float alpha;varying vec3 vN,vV;void main(){float f=1.-abs(dot(normalize(vN),normalize(vV)));
      gl_FragColor=vec4((vec3(.9,.7,1.)*(.35+f*f*1.6)+vec3(1.,.1,.12)*f*f)*alpha,1.);}` });
  // iso-bot-shield-v1c: keepers. Shields / bursts / sprites come and go and their materials are disposed; when the last
  // material of a kind was disposed, three.js released the compiled program, so every new shield compiled 7 programs
  // again (+3-4 on each break): 10-30 ms frames at duel start and when you hit the bot (the bot seemed to jump; your
  // 29 Nov 96 s round went 82 -> 182 programs). One keeper of each kind is drawn once at load (under the floor, then
  // hidden) and never disposed, so the programs stay compiled and every later shield reuses them.
  let keepers = null;
  function makeKeepers() {
    keepers = new T.Group(); keepers.name = 'iso-bot-shield-keepers'; keepers.position.y = -500;
    const mats = [rimMat(), olMat(), frameMat(), fireMat(), darkMat(), hexMat(new T.Color(1, 1, 1)), pillarMat(), spriteMat(tex['glow-triangle']), flashMat()];
    let frames = 0;
    for (const m of mats) { const k = new T.Mesh(G.quad, m); k.frustumCulled = false; k.onBeforeRender = () => { if (++frames > mats.length * 2) keepers.visible = false; }; keepers.add(k); }
    group.add(keepers);
  }
  const faceCam = (m) => { m.onBeforeRender = (r, s, cam) => { // lock to Z (up): turn around y only
    const w = m.parent; if (!w) return; const p = w.position, c = cam.matrixWorld.elements;
    m.rotation.y = Math.atan2(c[12] - p.x, c[14] - p.z); m.updateMatrixWorld(); }; };

  const sprite = (map) => { const m = new T.Mesh(G.quad, spriteMat(map)); m.frustumCulled = false;
    m.onBeforeRender = (r, sc, cam) => { m.quaternion.copy(cam.quaternion); m.updateMatrixWorld(); }; return m; };

  function makeShield() {
    const root = new T.Group(); group.add(root);
    const cap = (geo, mat, order, scale = SIZE) => { const m = new T.Mesh(geo, mat); m.scale.set(scale.x, scale.y, scale.z); m.position.y = CENTER + .02; m.renderOrder = order; m.frustumCulled = false; root.add(m); return m; };
    const s = {
      root, born: now(), seen: now(), spin: rnd() * 6.28,
      dark: cap(G.bottom, darkMat(), 30, { x: 60, y: 47 * .95, z: 50 }),
      fire: cap(G.bottom, fireMat(), 31, { x: 60, y: 47 * .95, z: 50 }),
      rim: cap(G.capsule, rimMat(), 33, { x: 60, y: 47 * .95, z: 50 }),
      ol: cap(G.capsule, olMat(), 32, { x: 60 * 1.01, y: 47 * .95 * 1.005, z: 50 * 1.01 }),
      frame: cap(G.frame, frameMat(), 34, { x: 60, y: 47 * .95, z: 55 }),
      pillar: new T.Mesh(G.pillar, pillarMat()), outer: new T.Mesh(G.hexa, hexMat(new T.Color(.128, .758, 1))),
      flowers: [], tris: [], nextFlower: 0, nextTri: 0,
    };
    for (const k of ['rim', 'ol', 'frame', 'fire', 'dark']) faceCam(s[k]);
    s.pillar.scale.set(18, 4.8, 18); s.pillar.position.y = .005; s.pillar.renderOrder = 29; root.add(s.pillar);
    s.outer.scale.setScalar(9); s.outer.position.y = .012; s.outer.rotation.y = Math.PI; s.outer.renderOrder = 29; root.add(s.outer);
    return s;
  }
  function dropObj(o) { o.parent?.remove(o); o.traverse((m) => { if (m.material) m.material.dispose(); }); }

  let clock = 0; const now = () => clock;

  function tickShield(s, t, dt) {
    const age = t - s.born, ramp = (a, d) => Math.max(0, Math.min(1, (age - a) / d));
    // form: rim reveals top-down through the folding mask in 0.3 s and is brighter while it does (MainRimINTRO
    // ColorScaleOverLife 1 -> ~1.4); frame flares in over 0.4 s (FrameINTRO colour + alpha x1 -> ~1.7) then holds
    const formRim = Math.min(1, age / FORM_RIM), formFrame = Math.min(1, age / FORM_FRAME);
    const ru = s.rim.material.uniforms; ru.time.value = t; ru.reveal.value = 1 - (1 - formRim) ** 2;
    ru.alpha.value = 1; ru.boost.value = age < FORM_RIM ? 1 + .4 * formRim : 1;
    s.ol.material.uniforms.alpha.value = ramp(.3, .1);
    s.frame.material.uniforms.alpha.value = age < FORM_FRAME ? 1.1 * (1 + .7 * formFrame) * formFrame ** .5 : 1.1 * (1 + .25 * Math.max(0, 1 - (age - FORM_FRAME) / .25));
    s.fire.material.uniforms.time.value = t; s.fire.material.uniforms.alpha.value = ramp(.2, .15);
    s.dark.material.uniforms.alpha.value = ramp(.2, .15);
    s.pillar.material.uniforms.alpha.value = ramp(0, .2) * .5;
    s.outer.material.uniforms.alpha.value = ramp(.2, .15) * .5;
    // HexaFlow: 1 / s, grows 0 -> 12.5 over its 2 s life, alpha .5 -> 0, colour .75/.52/1 x5
    if (age >= s.nextFlower) {
      s.nextFlower = age + 1;
      const m = new T.Mesh(G.hexa, hexMat(new T.Color(.75, .521, 1).multiplyScalar(1.6))); m.position.y = .01; m.rotation.y = Math.PI; m.renderOrder = 29;
      s.root.add(m); s.flowers.push({ m, at: t });
    }
    for (let i = s.flowers.length - 1; i >= 0; i--) {
      const f = s.flowers[i], u = (t - f.at) / 2;
      if (u >= 1) { dropObj(f.m); s.flowers.splice(i, 1); continue; }
      f.m.scale.setScalar(12.5 * u); f.m.material.uniforms.alpha.value = .5 * (1 - u);
    }
    // Tris: 10 / s from 0.3 s on a 40 cm ring 27 cm above the feet, drifting up, fading in, size curve .2 -> .3
    if (age > .3) while (s.nextTri <= age) {
      s.nextTri = Math.max(s.nextTri, .3) + .1;
      const a = rnd() * 6.283, sp = sprite(tex['glow-triangle']);
      sp.position.set(Math.cos(a) * .4, .27 + (rnd() - .5) * .1, Math.sin(a) * .4); sp.renderOrder = 35; s.root.add(sp);
      s.tris.push({ m: sp, at: t, life: .75 + rnd() * .25, v: [(rnd() - .5) * .2, .1 + rnd() * .2, (rnd() - .5) * .2], size: 1.5 + rnd() * .25, rot: rnd() * 6.28, rr: (rnd() - .5) * .6 * 6.28 });
    }
    for (let i = s.tris.length - 1; i >= 0; i--) {
      const p = s.tris[i], u = (t - p.at) / p.life;
      if (u >= 1) { dropObj(p.m); s.tris.splice(i, 1); continue; }
      p.m.position.x += p.v[0] * dt; p.m.position.y += p.v[1] * dt; p.m.position.z += p.v[2] * dt;
      p.m.scale.setScalar(p.size * (.2 + .1 * u)); const mu = p.m.material.uniforms;
      mu.color.value.setRGB(.584 + (.298 - .584) * u, .701 + (.514 - .701) * u, .922).multiplyScalar(1.3);
      mu.alpha.value = Math.min(1, u / .3) * (1 - u) ** .5; mu.spin.value = p.rot + p.rr * (t - p.at);
    }
  }

  // break: copies of the rim / frame that rise and swell while fading, a flash capsule, then 20 shards
  function breakBurst(s, t) {
    const root = new T.Group(); root.position.copy(s.root.position); group.add(root);
    const piece = (geo, mat, life, grow, order, z = 50) => { const m = new T.Mesh(geo, mat); m.scale.set(60, 47 * .95, z); m.position.y = CENTER + .02; m.renderOrder = order; m.frustumCulled = false; root.add(m); return { m, life, grow, v: .5 + rnd() * .5, base: m.scale.clone() }; };
    const rim = rimMat(); rim.uniforms.time.value = t;
    const frame = frameMat(); frame.uniforms.tint.value.setRGB(1, .8, 1.2);
    const flash = flashMat();
    const parts = [piece(G.frame, frame, .1, .15, 34, 55), piece(G.capsule, rim, .2, .21, 33), piece(G.capsule, rimMat(), .4, .25, 33), piece(G.capsule, flash, .1, .35, 36, 45)];
    parts[2].m.material.uniforms.time.value = t; parts[3].m.scale.multiplyScalar(1.3); parts[3].base = parts[3].m.scale.clone();
    for (const p of parts) if (p.m.material !== flash) faceCam(p.m);
    const shards = [];
    for (let i = 0; i < 20; i++) {
      const a = rnd() * 6.283, h = rnd() * 2.5 - .25, m = sprite(tex['glow-triangle']);
      m.position.set(Math.cos(a) * .5, Math.max(.05, CENTER + h * .5), Math.sin(a) * .5); m.visible = false; m.renderOrder = 37; root.add(m);
      shards.push({ m, life: .2 + rnd() * .1, size: .3 + rnd() * .4, v: [Math.cos(a) * .25, (rnd() - .3) * .3, Math.sin(a) * .25], rot: rnd() * 6.28 });
    }
    bursts.push({ root, parts, shards, at: t });
  }
  function tickBurst(b, t, dt) {
    const age = t - b.at; let alive = false;
    for (const p of b.parts) {
      const u = age / p.life; if (u >= 1) { p.m.visible = false; continue; } alive = true;
      p.m.scale.copy(p.base).multiplyScalar(1 + p.grow * u); p.m.position.y = CENTER + .02 + p.v * age;
      const un = p.m.material.uniforms; if (un.reveal) un.reveal.value = 1; if (un.boost) un.boost.value = 1.6;
      un.alpha.value = (1 - u) * (un.boost ? 1 : 1.6);
    }
    for (const s of b.shards) { // SmallRadianite_Bright: after 0.15 s, 0.2-0.3 s, 1.22/.67/3 -> .08/.04/.42
      const u = (age - .15) / s.life; if (u >= 1) { s.m.visible = false; continue; } alive = true; if (u < 0) continue;
      s.m.visible = true; s.m.position.x += s.v[0] * dt; s.m.position.y += s.v[1] * dt; s.m.position.z += s.v[2] * dt;
      s.m.scale.setScalar(s.size); const mu = s.m.material.uniforms;
      mu.color.value.setRGB(1.221 + (.081 - 1.221) * u, .672 + (.037 - .672) * u, 3 + (.422 - 3) * u).multiplyScalar(.6); mu.alpha.value = 1; mu.spin.value = s.rot;
    }
    return alive;
  }
  const wpos = new T.Vector3();
  function inScene(o, scene) { for (let x = o; x; x = x.parent) if (x === scene) return true; return false; }
  function follow(s, scene, t) {
    const p = s.root.position;
    let m = s.model;
    if (m) { m.updateWorldMatrix(true, false); wpos.setFromMatrixPosition(m.matrixWorld); }
    if (!m || !m.visible || !inScene(m, scene) || Math.hypot(wpos.x - p.x, wpos.z - p.z) > 1.5) {
      m = s.model = null;
      if (t - (s.lookAt ?? -1) < .25) return; s.lookAt = t; // look again at most 4x / s
      let best = 1.5;
      scene.traverse((o) => {
        if (!o.isSkinnedMesh || !o.visible || o === group) return;
        o.updateWorldMatrix(true, false); wpos.setFromMatrixPosition(o.matrixWorld);
        const d = Math.hypot(wpos.x - p.x, wpos.z - p.z); if (d < best) { best = d; m = o; }
      });
      if (!m) return; s.model = m; m.updateWorldMatrix(true, false); wpos.setFromMatrixPosition(m.matrixWorld);
    }
    p.x = wpos.x; p.z = wpos.z;
  }

  let lastT = null;
  return {
    // on: the ISO ULT card is running. snap / prev: the sim snapshots (actors), alpha: the render blend between them.
    update(on, scene, t, snap, prev, alpha) {
      if (!on || !scene) { if (group.visible) { group.visible = false; for (const s of shields.values()) dropObj(s.root); shields.clear(); for (const b of bursts.splice(0)) dropObj(b.root); } lastT = null; return; }
      if (!ready) { if (!loading && !failed) load(); return; }
      if (parent !== scene) { parent?.remove(group); scene.add(group); parent = scene; }
      if (!keepers) makeKeepers();
      group.visible = true;
      const dt = lastT == null ? 0 : Math.max(0, Math.min(.1, t - lastT)); lastT = t; clock = t;
      const prevBy = new Map((prev?.actors ?? []).map((a) => [a.id, a]));
      const seen = new Set();
      for (const a of snap?.actors ?? []) {
        const s0 = shields.get(a.id);
        if (!a.alive || a.isoShield !== 1) {
          if (s0) { if (a.alive && a.isoShield === 0) breakBurst(s0, t); dropObj(s0.root); shields.delete(a.id); }
          continue;
        }
        seen.add(a.id);
        const s = s0 ?? (shields.set(a.id, makeShield()), shields.get(a.id));
        // world position = position + offset (behaviour motion such as strafes lives in offset, like the game's actor renderer)
        const wp = (x) => ({ x: x.position.x + (x.offset?.x ?? 0), y: x.position.y + (x.offset?.y ?? 0), z: x.position.z + (x.offset?.z ?? 0) });
        const p = prevBy.get(a.id), k = p && p.alive ? Math.max(0, Math.min(1, alpha ?? 1)) : 1, q = wp(a), o = p ? wp(p) : q;
        s.root.position.set(o.x + (q.x - o.x) * k, o.y + (q.y - o.y) * k, o.z + (q.z - o.z) * k);
        // iso-bot-shield-v1b: follow the bot's drawn model (in Worker mode the sim-based blend sat ~0.5 m off a strafing
        // bot). The model = the visible skinned mesh nearest the sim position (re-found when lost or > 1.5 m away).
        follow(s, scene, t);
        tickShield(s, t, dt);
      }
      for (const [id, s] of shields) if (!seen.has(id)) { dropObj(s.root); shields.delete(id); }
      for (let i = bursts.length - 1; i >= 0; i--) if (!tickBurst(bursts[i], t, dt)) { dropObj(bursts[i].root); bursts.splice(i, 1); }
    },
    stats: () => ({ ready, failed, shields: shields.size, bursts: bursts.length }),
    // test hooks for previews (force a shield / break without the sim)
    _force: { load, make: makeShield, tick: tickShield, burst: breakBurst, tickBurst, setClock: (t) => { clock = t; }, group, shields },
    dispose() { for (const s of shields.values()) dropObj(s.root); shields.clear(); for (const b of bursts.splice(0)) dropObj(b.root); parent?.remove(group); },
  };
}
