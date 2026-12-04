// Kill Contract arena look for ISO ULT (28 Nov 2026, iso-arena-v1). Added to the game's own scene while a duel card
// runs (iso-display.mjs isoArenaSync), so it depth-sorts with the bots and covers. Unlit shaders, no shadows.
//
// Reconstruction for Three.js of Actor_Sequoia_X_StandardArena_Art (Unreal materials and Cascade don't run here),
// using its meshes, placements, textures and material-instance colours (exports/auto/iso-x-art):
//  InterverseSky   SEQ_X_Sky_SM x28 (42 m dome), SEQ_X_Sky_MI: curve colours 0.046/0.024/0.4 -> 0.059/0/0.404, oil lines
//                  (SEQ_X_Oil_TFX, U x2), flowmap distortion, the mountain band (SEQ_X_Mountains_TFX)
//  InterverseFloor SEQ_X_Sky_SM flattened, 5 cm up, SEQ_X_Ground_MI: dark goo, oil lines (Oil Pattern 1.271/.4/8 x .03),
//                  radial gradient .155/.211/.825, panners .005/.002/.01/.06
//  FlowerFloor     SEQ_X_Floor_01_SM x26.9, 7 cm up, SEQ_X_FloorPattern_MI: SEQ_X_Floor mask, colours dark .152/.102/.6,
//                  bright .3/.421/1, noise distortion .004 at +-.05/s
//  WaterSurface    SEQ_X_Floor_SM x26.8, 20 cm up, SEQ_X_Water_MI: .048/.068/.539, reflection .232/.198/.45 x .42,
//                  centre opacity .5, wave normal tile 7.5 m
//  NearRocks       SEQ_X_RockRing_SM 13 cm down; 11 rock formations (positions / yaws / scales from the actor);
//                  SEQ_X_RockFormation_03/04_MI: tint ~black, fog .22/.171/1 from 20 to 50 m
//  Ring            SEQ_X_Ring_SM x77.1 / x167 high, 67 cm down, SEQ_X_FogCard_MI additive .129/.096/.547
//  YellowThreads   SEQ_X_Threads_PS: SEQ_X_WindingWire_01_SM x1.45, SEQ_X_StarlightFlow_MAT additive (thread textures)
//  Waves           SEQ_X_Waves_PS: Wave_2 (2/s, 10 s, size .9-.7 x life .5 -> 2, height 0 -> 1) and Wave_3 (2.5/s, 6 s,
//                  size 1.2 x life .7 -> 1), random turn, SEQ_X_Waves_MAT (tile_20 + blurred tile)
import * as T from '/studio/vendor/three.module.js';

const ROOT = new URL('./iso-arena/', import.meta.url);
const R = (d) => d * Math.PI / 180;
// UE -> here: (X, Y, Z) cm -> (X, Z, -Y) m; yaw -> rotation.y; scale (X, Y, Z) -> (X, Z, Y)
const ROCKS = [
  ['rock1', 3691.3142, -549.59924, -22.39547, 99.52428, [.726238, .726238, .726238]],
  ['rock1', -3225.1824, 2092.9783, -163.48897, -175.4258, [-.6488454, .8295664, .72330415]],
  ['rock1', -2590.0627, -2812.8237, 12.99527, -90.42552, [-.6488454, .85492635, .58317775]],
  ['rock2', 3604.1958, 860.1117, -224.30139, 99.972244, [-.31478676, .587668, .32619345]],
  ['rock2', -2336.8975, 2650.2527, -168.17009, 220.6759, [.59450895, 1.2090694, .77539885]],
  ['rock2', -3343.363, 1330.3468, -86.334816, 47.547325, [.8066426, -.91685605, .6904463]],
  ['rock2', 3647.5715, 290.9701, -59.290573, 75.67588, [.59450895, 1.2090694, .77539885]],
  ['rock3', -3689.0947, -566.2112, -11.459404, -82.09242, [-1.0456562, 2.1871185, .8533542]],
  ['rock3', 547.82935, 3421.0317, -22.390594, 157.8587, [1, 1, 1]],
  ['rock3', 917.2771, -3666.9265, -11.231323, 9.253135, [-1.2783934, 2.1067045, 1.0751622]],
  ['rock4', 2689.7651, -2754.4775, 3.7296753, 45.44481, [-.8308915, .8368899, .65311235]],
];
const place = (m, X, Y, Z, yaw, s) => { m.position.set(X / 100, Z / 100, -Y / 100); m.rotation.y = R(yaw || 0); m.scale.set(s[0], s[2], s[1]); return m; };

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
const VS = `varying vec2 vUv;varying vec3 vW;varying vec3 vN;void main(){vUv=uv;vec4 w=modelMatrix*vec4(position,1.);vW=w.xyz;vN=normalize(mat3(modelMatrix)*normal);gl_Position=projectionMatrix*viewMatrix*w;}`;
const base = { toneMapped: false, fog: false };

export function createIsoArena() {
  const group = new T.Group(); group.name = 'iso-ult-arena'; group.visible = false;
  let ready = false, failed = false, loading = false;
  const tex = {}, u = { time: { value: 0 } };
  const waves = [];
  let lastNow = 0, spawnA = 0, spawnB = 0, rngState = 12345;
  const rnd = () => (rngState = (rngState * 1664525 + 1013904223) >>> 0) / 4294967296;

  async function load() {
    loading = true;
    try {
      const meshes = await fetch(new URL('meshes.json', ROOT)).then((r) => { if (!r.ok) throw Error('meshes ' + r.status); return r.json(); });
      const names = ['oil', 'oil-noise', 'flow1', 'flow2', 'mountains', 'floor', 'floor-noise', 'water-nm', 'thread1', 'thread2', 'wave-tile', 'wave-blur', 'exaflower', 'wall-packed', 'glow-triangle', 'wall-noise'];
      await Promise.all(names.map(async (n) => {
        const r = await fetch(new URL(n + '.png', ROOT)); if (!r.ok) throw Error(n + ' ' + r.status);
        const t = new T.Texture(await createImageBitmap(await r.blob(), { imageOrientation: 'flipY' }));
        t.wrapS = t.wrapT = T.RepeatWrapping; t.colorSpace = T.NoColorSpace; t.needsUpdate = true; tex[n] = t;
      }));
      build(Object.fromEntries(Object.entries(meshes).map(([k, v]) => [k, geometry(v)])));
      ready = true;
    } catch (e) { failed = true; console.warn('ISO ULT arena:', e); }
  }

  function build(G) {
    // sky dome (seen from inside)
    const sky = new T.Mesh(G.sky, new T.ShaderMaterial({ ...base, side: T.DoubleSide, depthWrite: false,
      uniforms: { time: u.time, oil: { value: tex.oil }, flow: { value: tex.flow1 }, mnt: { value: tex.mountains } },
      vertexShader: VS,
      fragmentShader: `uniform float time;uniform sampler2D oil,flow,mnt;varying vec3 vW;
        void main(){vec3 d=normalize(vW);float h=max(d.y,0.);float a=atan(d.z,d.x)/6.2831853+.5;
          vec3 c1=vec3(.046,.024,.4),c2=vec3(.059,0.,.404);
          vec3 col=mix(c1*.55,c2*.12,smoothstep(0.,.9,h))+vec3(.05,.03,.2)*exp(-h*9.);
          vec2 fl=(texture2D(flow,vec2(a*2.,h)+vec2(time*.004,0.)).rg-.5)*.08;
          float l=texture2D(oil,vec2(a*2.,h*1.)+fl+vec2(time*.006,-time*.003)).r;
          col+=vec3(.55,.45,1.)*l*.18*smoothstep(.04,.25,h)*(1.-smoothstep(.6,.95,h));
          float mv=clamp(h/.16,0.,1.);vec4 m=texture2D(mnt,vec2(a*3.,mv));
          float body=1.-m.r;col=mix(col,vec3(.008,.005,.02)+vec3(.14,.08,.6)*m.b*.35,body*(1.-mv*.15)*step(h,.16));
          gl_FragColor=vec4(col,1.);}` }));
    sky.scale.setScalar(28); sky.renderOrder = -10; group.add(sky);
    // dark goo ground beyond the floor
    const ground = new T.Mesh(G.sky, new T.ShaderMaterial({ ...base, side: T.DoubleSide,
      uniforms: { time: u.time, oil: { value: tex.oil }, flow: { value: tex.flow2 } },
      vertexShader: VS,
      fragmentShader: `uniform float time;uniform sampler2D oil,flow;varying vec3 vW;
        void main(){float r=length(vW.xz);vec2 p=vW.xz/42.;
          vec2 fl=(texture2D(flow,p*4.+vec2(time*.005,time*.002)).rg-.5)*.12;
          float l=texture2D(oil,p*vec2(8.,8.)+fl+vec2(time*.01,time*.06*.1)).r;
          vec3 col=vec3(.006,.003,.02)+vec3(1.271,.4,8.)*.03*l*.6;
          col+=vec3(.155,.211,.825)*.25*exp(-pow(r/16.,2.));
          gl_FragColor=vec4(col,1.);}` }));
    ground.scale.set(28.1, .0001, 28.1); ground.position.y = .05; group.add(ground);
    // hexagon flower floor
    const flower = new T.Mesh(G.flower, new T.ShaderMaterial({ ...base, transparent: true, depthWrite: false,
      uniforms: { time: u.time, map: { value: tex.floor }, noise: { value: tex['floor-noise'] } },
      vertexShader: VS,
      fragmentShader: `uniform float time;uniform sampler2D map,noise;varying vec2 vUv;
        void main(){vec2 n=(texture2D(noise,vUv*vec2(7.,10.)+vec2(time*.05,-time*.05)).rg-.5)*.008;
          vec4 m=texture2D(map,vUv+n);float inside=clamp(m.b*1.3,0.,1.)*(1.-m.g*.85);
          vec3 dark=vec3(.152,.102,.6),bright=vec3(.3,.421,1.);
          vec3 col=mix(dark,bright,m.r)*(.8+.7*m.r)+vec3(.35,.33,.75)*.55;
          float edge=m.r*m.g;col+=vec3(.9,.6,.2)*edge*.4;
          gl_FragColor=vec4(col,inside*.96);}` }));
    flower.scale.setScalar(26.9); flower.position.y = .07; flower.renderOrder = 1; group.add(flower);
    // shallow water over it
    const water = new T.Mesh(G.floor, new T.ShaderMaterial({ ...base, transparent: true, depthWrite: false,
      uniforms: { time: u.time, nm: { value: tex['water-nm'] } },
      vertexShader: VS,
      fragmentShader: `uniform float time;uniform sampler2D nm;varying vec3 vW;
        void main(){vec2 p=vW.xz/7.5;vec3 a=texture2D(nm,p+vec2(time*.02,time*.013)).rgb*2.-1.,b=texture2D(nm,p*1.7-vec2(time*.017,time*.025)).rgb*2.-1.;
          vec3 n=normalize(vec3((a.xy+b.xy)*.15,1.));vec3 v=normalize(cameraPosition-vW);
          float fr=pow(1.-clamp(v.y,0.,1.),3.);float sp=pow(max(0.,dot(reflect(-v,n.xzy),normalize(vec3(.2,1.,.3)))),40.);
          float r=length(vW.xz)/14.5;float op=mix(.5,.72,smoothstep(.2,1.,r));
          vec3 col=vec3(.25,.27,.75)*.7+vec3(.232,.198,.45)*.6*(fr+.25)+vec3(.85,.8,1.)*sp*.5;
          gl_FragColor=vec4(col,op*.55*(1.-smoothstep(.97,1.,r)));}` }));
    water.scale.setScalar(26.8); water.position.y = .2; water.renderOrder = 2; group.add(water);
    // rocks: near ring + far formations, near-black with violet distance fog
    const rockMat = new T.ShaderMaterial({ ...base, side: T.DoubleSide,
      vertexShader: VS,
      fragmentShader: `varying vec3 vW;varying vec3 vN;
        void main(){float d=length(vW-cameraPosition);float f=smoothstep(20.,50.,d);float hgt=clamp(vW.y/3.,0.,1.);
          vec3 col=vec3(.006,.005,.01)+vec3(.04,.03,.12)*max(0.,vN.y)*.4;col+=vec3(.22,.171,1.)*.06*(1.-hgt)*(1.-f);
          col=mix(col,vec3(.22,.171,1.)*.32,f*.85);gl_FragColor=vec4(col,1.);}` });
    const ring = new T.Mesh(G.rockRing, rockMat); ring.position.y = -.13; group.add(ring);
    for (const [k, X, Y, Z, yaw, s] of ROCKS) group.add(place(new T.Mesh(G[k], rockMat), X, Y, Z, yaw, s));
    // glow band at the dome's foot
    const band = new T.Mesh(G.ring, new T.ShaderMaterial({ ...base, transparent: true, depthWrite: false, blending: T.AdditiveBlending, side: T.DoubleSide,
      vertexShader: VS, fragmentShader: `varying vec3 vW;void main(){float h=clamp((vW.y+.67)/5.,0.,1.);float g=pow(1.-h,3.);gl_FragColor=vec4(vec3(.129,.096,.547)*g*1.4,1.);}` }));
    band.scale.set(77.1, 166.97, 77.1); band.position.y = -.667; group.add(band);
    // yellow threads overhead: light flowing along the wires
    const wire = new T.Mesh(G.wire, new T.ShaderMaterial({ ...base, transparent: true, depthWrite: false, blending: T.AdditiveBlending, side: T.DoubleSide,
      uniforms: { time: u.time, t1: { value: tex.thread1 }, t2: { value: tex.thread2 } },
      vertexShader: VS,
      fragmentShader: `uniform float time;uniform sampler2D t1,t2;varying vec2 vUv;
        void main(){float a=texture2D(t1,vec2(vUv.x*3.-time*.08,vUv.y)).r,b=texture2D(t2,vec2(vUv.x*1.5+time*.05,vUv.y)).r;
          float k=a*.6+b*.5;gl_FragColor=vec4(vec3(1.,.78,.32)*k*.55,1.);}` }));
    wire.scale.setScalar(1.45); group.add(wire);
    // wave arcs (pooled)
    const waveMat = new T.ShaderMaterial({ ...base, transparent: true, depthWrite: false, blending: T.AdditiveBlending, side: T.DoubleSide,
      uniforms: { time: u.time, tile: { value: tex['wave-tile'] }, blur: { value: tex['wave-blur'] }, alpha: { value: 1 } },
      vertexShader: VS,
      fragmentShader: `uniform float time,alpha;uniform sampler2D tile,blur;varying vec2 vUv;
        void main(){float a=texture2D(blur,vUv*vec2(2.,1.)+vec2(time*.05,0.)).r,b=texture2D(tile,vUv*vec2(4.,1.)-vec2(time*.03,0.)).r;
          float k=a*.7+b*.4;gl_FragColor=vec4(vec3(.5,.55,1.)*k*alpha*1.6,1.);}` });
    for (let k = 0; k < 40; k++) {
      const big = k < 22, m = new T.Mesh(big ? G.wave2 : G.wave3, waveMat.clone()); m.visible = false; m.position.y = .22;
      waves.push({ m, big, born: -1, life: big ? 10 : 6, s0: 1, turn: 0 }); group.add(m);
    }
  }


  // ---- Kill Contract covers (iso-arena-v2) ----------------------------------------------------------------------
  // The Studio walls with dropAt keep the walking / bullet collision; their grey meshes are hidden and replaced by
  // crystal covers in the same place: SEQ_X_Wall_Background_MI colours (dark .041/0/.497, bright .084/.053/.527)
  // under the hex-star SEQ_C_Shield_Exaflower pattern (G = outlines, R = glowing fill), jagged broken top. Timeline on
  // the sim clock (snapshot.isoDuel.t): form 0-0.6 s, warning flicker the last 1 s (FXC_Sequoia_4_WindDown_Arena_Only
  // lives 1 s with the Wall_Near_Break sound), dissolve dropAt-0.2 -> dropAt+0.15 from the top with a hot edge, and
  // glowing triangle shards (SEQ_X_GlowTriangle_TFX) thrown off.
  const coverMat = () => new T.ShaderMaterial({ ...base,
    uniforms: { time: u.time, k: { value: 0 }, warn: { value: 0 }, form: { value: 1 }, hgt: { value: 5 }, len: { value: 2 }, exa: { value: tex.exaflower }, pk: { value: tex['wall-packed'] }, nz: { value: tex['wall-noise'] } },
    vertexShader: `varying vec3 vL;varying vec3 vN;varying vec3 vW;varying vec3 vLN;void main(){vL=position;vLN=normal;vN=normalize(normalMatrix*normal);vec4 w=modelMatrix*vec4(position,1.);vW=w.xyz;gl_Position=projectionMatrix*viewMatrix*w;}`,
    fragmentShader: `uniform float time,k,warn,form,hgt,len;uniform sampler2D exa,pk,nz;varying vec3 vL;varying vec3 vN;varying vec3 vW;varying vec3 vLN;
      void main(){float y=vL.y/hgt+.5;vec2 uv=vec2(abs(vLN.x)>.5?vL.z:vL.x,vL.y)/1.15;vec2 uv2=vec2(abs(vLN.x)>.5?vL.z:vL.x,vL.y)/1.5;
        float n=texture2D(nz,uv*.35+vec2(0.,time*.02)).r;
        float top=1.-smoothstep(.0,.05,y-(.93-n*.09));                    // jagged broken top
        float dis=texture2D(pk,uv*.6).b*.6+n*.4;                            // hex-ish dissolve noise
        float cut=y+dis*.35;float thr=1.35-k*1.6;                           // eats from the top down
        if(top<.5||cut>thr||y>form*1.15)discard;
        // iso-duel-v3 look (user's in-game screenshot): pale lavender bands between the flowers, each flower ringed by a
        // bright white line (so two white lines run along every band), violet flower interiors, ~1 m tiles
        vec4 e=texture2D(exa,uv2);
        float band=smoothstep(.25,.75,e.g-min(e.r,e.b)*.6);                 // G band = the lattice between shapes
        float inner=clamp(min(e.r,e.b)-e.g*.35,0.,1.);                      // white interior of the stars / hexagons
        float fringe=clamp((e.r+e.b)*.5-e.g,0.,1.)*(1.-inner);              // magenta fringe just inside the outline
        float line=smoothstep(.12,.28,e.g)*(1.-smoothstep(.42,.6,e.g));      // white rings where the band starts
        vec3 deep=vec3(.34,.27,.88),mid=vec3(.55,.49,1.),lav=vec3(.70,.66,1.),white=vec3(1.,.98,1.); // screen colours from the screenshot
        vec3 col=mix(deep,mid,clamp(fringe*1.6+(1.-inner)*.5,0.,1.));    // flower interiors: violet, lighter at the rim
        col=mix(col,lav,band);                                              // pale lavender lattice
        col=mix(col,white,line*.95);                                        // the white outlines
        col*=.9+.15*y;                                                      // a touch brighter up the wall
        col+=vec3(.3,.28,.4)*(1.-smoothstep(0.,.1,y));                   // glow where it meets the floor
        float edge=smoothstep(.07,0.,len*.5-abs(vL.x));                     // thin bright vertical edges
        if(abs(vLN.x)>.5)edge=1.;
        col=mix(col,white,edge*.85);
        float flow=texture2D(pk,uv*.5+vec2(time*.03,time*.05)).g;col+=vec3(.12,.1,.2)*flow;
        col+=vec3(1.,.95,1.)*smoothstep(.12,0.,thr-cut)*1.4;                // hot dissolve edge
        col+=vec3(.6,.5,1.)*smoothstep(.06,0.,form*1.15-y)*1.2;             // forming edge
        col*=1.+warn*(.35+.35*sin(time*38.));
        float fres=pow(1.-abs(dot(normalize(vN),normalize(cameraPosition-vW))),2.);col+=vec3(.5,.45,1.)*fres*.35;
        gl_FragColor=vec4(col,1.);}` });
  let cov = null; // { key, list: [{ mesh, size, matrix }], shards }
  const shardGeo = new T.BufferGeometry(), SHARDS = 240;
  shardGeo.setAttribute('position', new T.BufferAttribute(new Float32Array(SHARDS * 3), 3).setUsage(T.DynamicDrawUsage));
  shardGeo.setAttribute('a', new T.BufferAttribute(new Float32Array(SHARDS), 1).setUsage(T.DynamicDrawUsage));
  const shardVel = new Float32Array(SHARDS * 3), shardBorn = new Float32Array(SHARDS).fill(-1);
  let shardPts = null, lastT = 0, shardNext = 0;
  function covers(scene, duel, now) {
    // iso-arena-v3: built from snapshot.isoDuel.covers (box centre / size / turn of each cover wall), so it works the
    // same in Worker mode; the Studio walls are transparent (collision only) on the card.
    const key = JSON.stringify(duel.covers || []);
    if (!cov || cov.key !== key) {
      if (!duel.covers?.length) return;
      if (cov) for (const c of cov.list) { group.remove(c.mesh); c.mesh.geometry.dispose(); c.mesh.material.dispose(); }
      const list = duel.covers.map((c) => {
        const size = new T.Vector3(c.s.x, c.s.y, c.s.z);
        const m = new T.Mesh(new T.BoxGeometry(size.x, size.y, size.z), coverMat()); m.userData.isoCrystal = true;
        m.position.set(c.p.x, c.p.y, c.p.z); m.rotation.y = c.r; m.updateMatrix(); m.material.uniforms.hgt.value = size.y; m.material.uniforms.len.value = size.x; group.add(m);
        return { mesh: m, size };
      });
      if (!shardPts) {
        shardPts = new T.Points(shardGeo, new T.ShaderMaterial({ ...base, transparent: true, depthWrite: false, blending: T.AdditiveBlending,
          uniforms: { map: { value: tex['glow-triangle'] } },
          vertexShader: `attribute float a;varying float vA;void main(){vA=a;vec4 mv=modelViewMatrix*vec4(position,1.);gl_PointSize=a>0.?(90./-mv.z)*(.6+.4*a):0.;gl_Position=projectionMatrix*mv;}`,
          fragmentShader: `uniform sampler2D map;varying float vA;void main(){float m=texture2D(map,gl_PointCoord).r;gl_FragColor=vec4(vec3(.75,.65,1.)*m*vA*1.5,1.);}` }));
        shardPts.frustumCulled = false; group.add(shardPts);
      }
      cov = { key, list };
    }
    const t = duel.t, drop = duel.dropAt;
    if (t < lastT - .5) { shardBorn.fill(-1); } // a new duel
    // emit shards while the covers dissolve
    if (t >= drop - .2 && t <= drop + .2 && lastT < drop + .2) {
      const n = Math.max(0, Math.round((Math.min(t, drop + .2) - Math.max(lastT, drop - .2)) / .4 * SHARDS * .9));
      for (let k = 0; k < n; k++) {
        const c = cov.list[(shardNext + k) % cov.list.length], i = shardNext % SHARDS; shardNext++;
        const e = c.mesh.matrix.elements, lx = (rnd() - .5) * c.size.x, ly = (rnd() * .9 - .45) * c.size.y, lz = (rnd() - .5) * c.size.z;
        const pos = new T.Vector3(lx, ly, lz).applyMatrix4(c.mesh.matrix);
        shardGeo.attributes.position.array.set([pos.x, pos.y, pos.z], i * 3);
        shardVel.set([(rnd() - .5) * 2.2, 1.2 + rnd() * 2.2, (rnd() - .5) * 2.2], i * 3); shardBorn[i] = now;
      }
    }
    lastT = t;
    const P = shardGeo.attributes.position.array, A = shardGeo.attributes.a.array, dt = 1 / 60;
    for (let i = 0; i < SHARDS; i++) {
      if (shardBorn[i] < 0) { A[i] = 0; continue; }
      const age = now - shardBorn[i]; if (age > 1.3) { shardBorn[i] = -1; A[i] = 0; continue; }
      P[i * 3] += shardVel[i * 3] * dt; P[i * 3 + 1] += shardVel[i * 3 + 1] * dt; P[i * 3 + 2] += shardVel[i * 3 + 2] * dt;
      shardVel[i * 3 + 1] -= .6 * dt; A[i] = (1 - age / 1.3) * Math.min(1, age * 8);
    }
    shardGeo.attributes.position.needsUpdate = true; shardGeo.attributes.a.needsUpdate = true;
    // iso-duel-v3c: the covers are fully up the moment a duel starts (they used to rise over 0.6 s, and you could see
    // over them which way the bot walked to its cover)
    const form = 1, warn = t >= drop - 1 && t < drop - .2 ? Math.min(1, (t - drop + 1) / .3) : 0;
    const k = Math.max(0, Math.min(1, (t - (drop - .2)) / .35));
    for (const c of cov.list) {
      c.mesh.visible = k < 1;
      const U = c.mesh.material.uniforms; U.k.value = k; U.warn.value = warn; U.form.value = form;
    }
  }

  function spawn(big, now) {
    const w = waves.find((x) => x.big === big && x.born < 0);
    if (!w) return;
    w.born = now; w.turn = rnd() * Math.PI * 2; w.s0 = big ? .7 + rnd() * .2 : 1.2; w.m.visible = true;
  }

  return {
    group,
    // on: a duel card is running; scene: the game's scene; now: seconds (any clock); duel: snapshot.isoDuel
    update(on, scene, now, duel) {
      if (!on) { group.visible = false; return; }
      if (!ready) { if (!failed && !loading) load(); return; }
      if (group.parent !== scene) scene.add(group);
      group.visible = true;
      u.time.value = now;
      const dt = Math.min(.25, Math.max(0, now - lastNow)); lastNow = now;
      spawnA += dt * 2; spawnB += dt * 2.5;
      while (spawnA >= 1) { spawnA -= 1; spawn(true, now); }
      while (spawnB >= 1) { spawnB -= 1; spawn(false, now); }
      if (duel) covers(scene, duel, now);
      for (const w of waves) {
        if (w.born < 0) continue;
        const t = (now - w.born) / w.life;
        if (t >= 1 || t < 0) { w.born = -1; w.m.visible = false; continue; }
        const grow = w.big ? .5 + 1.5 * t : .7 + .3 * t, s = w.s0 * grow;
        w.m.scale.set(s, Math.max(.001, t), s); w.m.rotation.y = w.turn;
        w.m.material.uniforms.alpha.value = Math.min(1, t * 6) * (1 - t) * (1 - t);
      }
    },
    stats: () => ({ ready, failed, waves: waves.filter((w) => w.born >= 0).length }),
  };
}
