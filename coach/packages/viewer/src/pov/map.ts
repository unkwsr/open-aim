/** openVaim's map (GLB, KTX2 textures) with its baked light, from the files Coach serves. */
import * as THREE from "three";
import { GLTFLoader } from "three/addons/loaders/GLTFLoader.js";
import { KTX2Loader } from "three/addons/loaders/KTX2Loader.js";
import { MeshoptDecoder } from "three/addons/libs/meshopt_decoder.module.js";
import type { Fetch } from "./models.js";

interface Lightmaps {
  K: number;
  shRange: number;
  brightness?: number;
  atlases: Record<string, { K?: number }>;
  inst: Record<string, { a: number; cb: [number, number]; cs: [number, number] }>;
}

async function atlas(get: Fetch, name: string, colorSpace: THREE.ColorSpace): Promise<THREE.Texture> {
  const t = new THREE.Texture(await createImageBitmap(new Blob([await get(name)]), { colorSpaceConversion: "none", premultiplyAlpha: "none" }));
  t.flipY = false;
  t.colorSpace = colorSpace;
  t.generateMipmaps = false;
  t.minFilter = t.magFilter = THREE.LinearFilter;
  t.needsUpdate = true;
  return t;
}

/** Flat material lit by the baked light of openVaim's map files (packed irradiance + SH direction). */
function baked(src: THREE.MeshStandardMaterial, lm: Lightmaps | null, irr: THREE.Texture | null, sh: THREE.Texture | null): THREE.MeshBasicMaterial {
  const m = new THREE.MeshBasicMaterial({
    color: src.color,
    map: src.map,
    transparent: src.transparent,
    opacity: src.opacity,
    alphaTest: src.alphaTest,
    side: src.side,
    depthWrite: src.depthWrite,
    vertexColors: src.vertexColors,
  });
  if (!lm || !irr || !sh) return m;
  m.onBeforeCompile = (s) => {
    Object.assign(s.uniforms, { lmIrr: { value: irr }, lmSH: { value: sh }, lmK: { value: lm.K * (lm.brightness ?? 1) }, lmRange: { value: lm.shRange }, lmGlow: { value: src.emissive } });
    s.vertexShader =
      "attribute vec2 lmUv; varying vec2 vLmUv; varying vec3 vLmN;\n" +
      s.vertexShader.replace("#include <begin_vertex>", "vLmUv = lmUv; vLmN = normalize( mat3( modelMatrix ) * normal );\n#include <begin_vertex>");
    s.fragmentShader =
      "uniform sampler2D lmIrr; uniform sampler2D lmSH; uniform float lmK; uniform float lmRange; uniform vec3 lmGlow; varying vec2 vLmUv; varying vec3 vLmN;\n" +
      s.fragmentShader.replace(
        "#include <aomap_fragment>",
        `{ vec4 e = texture2D( lmIrr, vLmUv );
           vec3 n = normalize( vLmN ); if ( ! gl_FrontFacing ) n = - n;
           vec3 d = texture2D( lmSH, vLmUv ).rgb * ( 2.0 * lmRange ) - lmRange;
           float dir = max( 0.0, dot( d, vec3( n.x, n.y, - n.z ) ) + 0.28209479 ) / 0.28209479;
           reflectedLight.indirectDiffuse = e.rgb * lmK * exp2( floor( e.a * 255.0 + 0.5 ) - 255.0 ) * dir * RECIPROCAL_PI + lmGlow; }
         #include <aomap_fragment>`,
      );
  };
  return m;
}

export async function loadMap(get: Fetch, renderer: THREE.WebGLRenderer, files: string[]): Promise<THREE.Object3D> {
  const ktx2 = new KTX2Loader().setTranscoderPath("basis/").detectSupport(renderer);
  const loader = new GLTFLoader().setKTX2Loader(ktx2).setMeshoptDecoder(MeshoptDecoder);
  const { scene } = await loader.parseAsync(await get("map.glb"), "");
  const lm = files.includes("lightmaps.json") ? (JSON.parse(new TextDecoder().decode(await get("lightmaps.json"))) as Lightmaps) : null;
  const irr = lm ? await atlas(get, "irr.png", THREE.SRGBColorSpace) : null;
  const sh = lm ? await atlas(get, "sh.png", THREE.NoColorSpace) : null;
  const lit = new Map<THREE.Material, THREE.Material>();
  const flat = new Map<THREE.Material, THREE.Material>();
  const gone: THREE.Object3D[] = [];
  scene.traverse((o) => {
    if (o.name.startsWith("CollOnly_")) gone.push(o);
    if (!(o instanceof THREE.Mesh)) return;
    const src = o.material as THREE.MeshStandardMaterial;
    let id: string | undefined;
    for (let p: THREE.Object3D | null = o; p && !id; p = p.parent) id = /#(\d+)/.exec(String(p.userData["name"] ?? p.name))?.[1];
    const at = id ? lm?.inst[id] : undefined;
    const geo = o.geometry as THREE.BufferGeometry;
    const uv1 = geo.getAttribute("uv1") as THREE.BufferAttribute | undefined;
    const cache = at && uv1 ? lit : flat;
    if (at && uv1) {
      const g = new THREE.BufferGeometry();
      for (const [k, v] of Object.entries(geo.attributes)) g.setAttribute(k, v);
      g.setIndex(geo.index);
      const uv = new Float32Array(uv1.count * 2);
      for (let i = 0; i < uv1.count; i++) {
        uv[i * 2] = uv1.getX(i) * at.cs[0] + at.cb[0];
        uv[i * 2 + 1] = uv1.getY(i) * at.cs[1] + at.cb[1];
      }
      g.setAttribute("lmUv", new THREE.BufferAttribute(uv, 2));
      o.geometry = g;
    }
    let mat = cache.get(src);
    if (!mat) cache.set(src, (mat = cache === lit ? baked(src, lm, irr, sh) : baked(src, null, null, null)));
    o.material = mat;
  });
  for (const o of gone) o.removeFromParent();
  scene.updateMatrixWorld(true);
  scene.traverse((o) => (o.matrixAutoUpdate = false));
  return scene;
}
