// vc-ui metal: liquid gold for a new record. The text keeps the shapes of the display font, flat faces and sharp edges; gold runs
// along and off its edges as a liquid (fluid() below: it runs, collects, stretches, tears and falls). WebGL, drawn when asked:
//   __vcMetal.word({ w, h, top, bottom, draw })   __vcMetal.number({ font, px })   __vcMetal.sheet(w, h) = a poured plate as a data: URL
// No WebGL (or a lost context): they return null and the CSS gold stays.
(() => {
  if (window.__vcMetal) return;
  // THE gold of a record, dark to light. The shaders below use it, and the stylesheets as --g1 .. --g5 (word, score, plate, lines, bars).
  const GOLD = ["#40270e", "#936524", "#d4a34f", "#eec783", "#fdeac2"];
  GOLD.forEach((c, i) => document.documentElement.style.setProperty(`--g${i + 1}`, c));
  const G3 = GOLD.map((c) => `vec3(${[1, 3, 5].map((i) => (parseInt(c.slice(i, i + 2), 16) / 255).toFixed(3))})`);
  const VS = "attribute vec2 p;varying vec2 u;void main(){u=vec2(p.x*.5+.5,.5-p.y*.5);gl_Position=vec4(p,0.,1.);}";
  const NOISE = `float h(vec2 p){p=fract(p*vec2(123.34,456.21));p+=dot(p,p+45.32);return fract(p.x*p.y);}
float n(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*f*(f*(f*6.-15.)+10.);return mix(mix(h(i),h(i+vec2(1,0)),f.x),mix(h(i+vec2(0,1)),h(i+vec2(1,1)),f.x),f.y);}
float box(float x,float a,float b,float e){return smoothstep(a-e,a+e,x)*(1.-smoothstep(b-e,b+e,x));}
float pour(vec2 p){vec2 w=vec2(n(p*.9+vec2(t*.11,3.)),n(p*.9+vec2(7.,t*-.09)));return n(p+w*2.2+vec2(t*.13,t*.05))+.4*n(p*2.1-w*1.6+vec2(-t*.1,4.));}   // slow currents, folded into themselves
vec3 tone(float e){vec3 c=mix(${G3[0]},${G3[1]},smoothstep(.08,.22,e));c=mix(c,${G3[2]},smoothstep(.27,.4,e));c=mix(c,${G3[3]},smoothstep(.64,.84,e));return mix(c,${G3[4]},smoothstep(1.06,1.24,e));}   // a few clear steps, like the rest of the interface
`;
  // a flat plate of poured gold
  const FS_SHEET = `precision highp float;varying vec2 u;uniform vec2 s;uniform float l,t;
${NOISE}void main(){
  vec2 q=(u-.5)*s/s.y,p=q*vec2(.3,.42)+3.;float e0=.02,w=pour(p);vec2 fl=vec2(pour(p+vec2(e0,0.))-w,pour(p+vec2(0.,e0))-w)/e0;
  vec3 N=normalize(vec3(-fl*.11,1.02)),V=normalize(vec3(-q.x*.13,-q.y*.5,1.)),R=reflect(-V,N);float y=-R.y+R.x*.22+.16-q.y*.25;
  float e=.045+.2*smoothstep(-.8,.6,y)+1.2*box(y,.24,.6,.05)*(.8+.2*R.x)+.5*box(y,-.02,.07,.035)+.42*box(y,-.46,-.27,.045)+.75*box(R.x,-.9,-.56,.07)*box(R.y,-.7,.6,.2)+.4*box(R.x,.58,.82,.06)+.24;
  float k=q.x+q.y*.42+R.x*.5-(l*1.5-.75)*s.x/s.y;e+=(exp(-k*k*26.)*1.4+exp(-k*k*3.2)*.34)*step(-.2,l)*step(l,1.2);
  gl_FragColor=vec4(tone(e*.56+.03),1.);}`;
  // The word: the letters of the display font as a distance field m (r fine, g coarse, ba its slope), so their edges stay sharp and their faces flat.
  // f = the distance to the liquid, joined to them without a seam; l = the light that travels, t = time.
  const FS_WORD = `precision highp float;varying vec2 u;uniform sampler2D m;uniform vec2 s,band;uniform sampler2D f;uniform vec4 fl;uniform float l,t,px,bv;
${NOISE}vec3 join(vec3 a,vec3 b,float r){float h=clamp(.5+.5*(b.x-a.x)/r,0.,1.);vec3 o=mix(b,a,h);o.x-=r*h*(1.-h);return o;}
vec3 word(vec2 P){vec2 Q=vec2(clamp(P.x,1.,s.x-1.),clamp(P.y,band.x+1.,band.y-1.));vec4 x=texture2D(m,vec2(Q.x/s.x,(Q.y-band.x)/(band.y-band.x)));float f=(x.r-.5)*24.,g=(x.g-.5)*400.;return vec3(mix(f,g,smoothstep(8.,11.,abs(g)))+distance(P,Q),x.ba*2.-1.);}
void main(){
  vec2 P=u*s;vec3 d=word(P);
  float F=(texture2D(f,u).r-fl.w)*fl.z;if(F<8.){vec2 o=fl.xy;vec2 G=vec2(texture2D(f,u+vec2(o.x,0.)).r-texture2D(f,u-vec2(o.x,0.)).r,texture2D(f,u+vec2(0.,o.y)).r-texture2D(f,u-vec2(0.,o.y)).r);d=join(d,vec3(F,G/(length(G)+1e-3)),bv*1.1);}
  vec2 fo=fl.xy*1.6;vec2 fc=vec2(texture2D(f,u+vec2(fo.x,0.)).a-texture2D(f,u-vec2(fo.x,0.)).a,texture2D(f,u+vec2(0.,fo.y)).a-texture2D(f,u-vec2(0.,fo.y)).a)*(fl.w>0.?4.:1.);   // the gold that runs over the faces
  float a=clamp(.5-d.x*px,0.,1.);if(a<=0.){gl_FragColor=vec4(0.);return;}
  vec2 q=(P-vec2(s.x*.5,(band.x+band.y)*.5))/(band.y-band.x);float in_=clamp(-d.x/bv,0.,1.),ed=1.-in_;q.y=min(q.y,.6);                       // 1 at the edge, 0 on the flat face
  vec2 p=q*vec2(.8,1.5);float e0=.02,w=pour(p);vec2 cu=vec2(pour(p+vec2(e0,0.))-w,pour(p+vec2(0.,e0))-w)/e0;
  vec3 N=normalize(vec3(d.yz*ed*1.15-cu*.1*in_-fc*.16,1.));
  vec3 V=normalize(vec3(-q.x*.13,-q.y*.62,1.)),R=reflect(-V,N);float y=-R.y+R.x*.2+.2-q.y*.34;
  float e=.04+.2*smoothstep(-.8,.6,y);
  e+=.62*box(y,.2,.62,.07)*(.8+.2*R.x)+.3*box(y,-.06,.04,.05)+.34*box(y,-.5,-.27,.06);                                          // the soft light above and two strips below
  e+=.4*box(R.x,-.95,-.5,.09)*box(R.y,-.7,.6,.2)+.35*box(R.x,.5,.85,.08)+.05*in_;
  float L=(l*1.5-.75)*s.x/(band.y-band.x),z=q.x+q.y*.42+R.x*.35-L,sw=exp(-z*z*26.)*.95+exp(-z*z*3.2)*.08;                     // the light that travels
  e+=sw*step(-.2,l)*step(l,1.2);
  // a run on the face: lit from above left, dark along its lower front, with a thin shadow under it
  float E=texture2D(f,u).a*(fl.w>0.?4.:1.);vec2 fn=fc/(length(fc)+.03);float li=dot(fn,vec2(.62,.78)),rim=smoothstep(.1,.17,E)*(1.-smoothstep(.2,.42,E));
  float wet=smoothstep(.1,.17,E),dk=in_*(rim*max(0.,-li)*.62+(1.-smoothstep(.09,.13,E))*smoothstep(.01,.06,E)*(.25+.75*max(0.,-li))*.6);
  e=e*(1.-dk)+in_*(wet*.07+rim*max(0.,li)*.34);
  vec3 col=tone(e);
  gl_FragColor=vec4(col*a,a);}`;
  let bad = false;
  function gl(w, h, fs) {
    if (bad) return null;
    const cv = document.createElement("canvas"); cv.width = w; cv.height = h;
    const g = cv.getContext("webgl", { alpha: true, premultipliedAlpha: true, antialias: false, preserveDrawingBuffer: true });
    if (!g) { bad = true; return null; }
    const sh = (type, src) => { const x = g.createShader(type); g.shaderSource(x, src); g.compileShader(x); return x; };
    const p = g.createProgram(); g.attachShader(p, sh(g.VERTEX_SHADER, VS)); g.attachShader(p, sh(g.FRAGMENT_SHADER, fs)); g.linkProgram(p);
    if (!g.getProgramParameter(p, g.LINK_STATUS)) { console.warn("vc metal:", g.getProgramInfoLog(p)); bad = true; return null; }
    g.useProgram(p); g.bindBuffer(g.ARRAY_BUFFER, g.createBuffer()); g.bufferData(g.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), g.STATIC_DRAW);
    const at = g.getAttribLocation(p, "p"); g.enableVertexAttribArray(at); g.vertexAttribPointer(at, 2, g.FLOAT, false, 0, 0); g.viewport(0, 0, w, h);
    const U = (n) => g.getUniformLocation(p, n); g.uniform2f(U("s"), w, h);
    return { cv, g, U };
  }
  function texture(g, w, h, data) {
    g.bindTexture(g.TEXTURE_2D, g.createTexture()); g.pixelStorei(g.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false);
    g.texImage2D(g.TEXTURE_2D, 0, g.RGBA, w, h, 0, g.RGBA, g.UNSIGNED_BYTE, data);
    for (const [k, v] of [[g.TEXTURE_WRAP_S, g.CLAMP_TO_EDGE], [g.TEXTURE_WRAP_T, g.CLAMP_TO_EDGE], [g.TEXTURE_MIN_FILTER, g.LINEAR], [g.TEXTURE_MAG_FILTER, g.LINEAR]]) g.texParameteri(g.TEXTURE_2D, k, v);
  }
  // distance to the nearest pixel on the other side of the edge (Felzenszwalb), one pass per axis
  function distance(alpha, w, h, inside) {
    const INF = 1e9, f = new Float32Array(w * h), m = Math.max(w, h), v = new Int32Array(m), z = new Float32Array(m + 1), line = new Float32Array(m);
    for (let i = 0; i < f.length; i++) { const a = inside ? alpha[i * 4 + 3] / 255 : 1 - alpha[i * 4 + 3] / 255, q = Math.max(0, a - .5); f[i] = a >= 1 ? INF : q * q; } // partly covered pixels say where in them the edge runs
    const pass = (n, at, step) => {
      let k = 0; v[0] = 0; z[0] = -INF; z[1] = INF;
      for (let q = 0; q < n; q++) line[q] = f[at + q * step];
      for (let q = 1; q < n; q++) {
        let s = (line[q] + q * q - line[v[k]] - v[k] * v[k]) / (2 * q - 2 * v[k]);
        while (k > 0 && s <= z[k]) { k--; s = (line[q] + q * q - line[v[k]] - v[k] * v[k]) / (2 * q - 2 * v[k]); }
        k++; v[k] = q; z[k] = s; z[k + 1] = INF;
      }
      k = 0;
      for (let q = 0; q < n; q++) { while (z[k + 1] < q) k++; f[at + q * step] = (q - v[k]) * (q - v[k]) + line[v[k]]; }
    };
    for (let x = 0; x < w; x++) pass(h, x, w);
    for (let y = 0; y < h; y++) pass(w, y * w, 1);
    for (let i = 0; i < f.length; i++) f[i] = Math.sqrt(f[i]);
    return f;
  }
  function blur(a, w, h) { // 3 x 3 box, so the ridges of the distance field turn softly
    const o = new Float32Array(a.length);
    for (let y = 1; y < h - 1; y++) for (let x = 1; x < w - 1; x++) { const i = y * w + x; o[i] = (a[i] * 4 + (a[i - 1] + a[i + 1] + a[i - w] + a[i + w]) * 2 + a[i - w - 1] + a[i - w + 1] + a[i + w - 1] + a[i + w + 1]) / 16; }
    return o;
  }
  // The liquid, solved in one dimension where it is thin: a film that runs along every outline, thick parts faster, and threads that hang where it
  // collects. A thread is fed by the film, stretches under its head, drains, thins where it is thinnest and tears; the drop falls, the rest springs back.
  // d = distance to the letters in css px (minus inside), W x H at `scale`, from y = top. F = distance to the liquid over w x h, one texel = 2 px.
  function fluid({ d, W, H, scale, top, w, h, z }) {
    const fw = Math.ceil(w / 2), fh = Math.ceil(h / 2), FAR = 40, F = new Float32Array(fw * fh).fill(FAR), E = new Float32Array(fw * fh), DS = 3 * z, SEG = 14;
    let seed = 77, clock = 0; const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
    const D = (x, y) => { const i = Math.round(x * scale), j = Math.round((y - top) * scale); return i < 1 || j < 1 || i >= W - 1 || j >= H - 1 ? 99 : d[j * W + i]; };
    // the outlines as closed chains of points DS apart, walked along the edge with the letter on the right
    const px = [], py = [], tx = [], ty = [], ring = [], seen = new Uint8Array(W * H);
    const slope = (x, y) => { const e = 1.5 / scale, a = D(x + e, y) - D(x - e, y), b = D(x, y + e) - D(x, y - e), l = Math.hypot(a, b) || 1; return [a / l, b / l]; };
    for (let j = 2; j < H - 2; j++) for (let i = 2; i < W - 2; i++) {
      const q = j * W + i; if (seen[q] || d[q] > 0 || d[q - 1] <= 0) continue;
      let x = i / scale, y = j / scale + top; const x0 = x, y0 = y, from = px.length; let n = 0;
      for (; n < 4000; n++) {
        const [a, b] = slope(x, y), e = D(x, y); x -= a * e * .7; y -= b * e * .7; px.push(x); py.push(y); tx.push(-b); ty.push(a);
        const u = Math.round(x * scale), v = Math.round((y - top) * scale), m = Math.ceil(DS * scale * .7) + 1; for (let g = -m; g <= m; g++) for (let f = -m; f <= m; f++) { const k = (v + g) * W + u + f; if (k >= 0 && k < seen.length) seen[k] = 1; }
        x += -b * DS; y += a * DS; if (n > 5 && Math.hypot(x - x0, y - y0) < DS * 1.1) { n++; break; }
      }
      if (n < 8 || n >= 4000) { for (const o of [px, py, tx, ty]) o.length = from; continue; }
      ring.push([from, px.length]);
    }
    const N = px.length, f = new Float32Array(N).fill(.5), q = new Float32Array(N), hold = Float32Array.from({ length: N }, () => 1.5 + rnd() * 2.4), down = (i) => -tx[i];
    // for every texel near an outline: the point of it that is closest
    const near = [], who = []; { const best = new Float32Array(fw * fh).fill(99), id = new Int32Array(fw * fh).fill(-1), m = Math.ceil(6 * z) + 1;
      for (let i = 0; i < N; i++) { const u = Math.round(px[i] / 2 - .5), v = Math.round(py[i] / 2 - .5); for (let b = Math.max(0, v - m); b <= Math.min(fh - 1, v + m); b++) for (let a = Math.max(0, u - m); a <= Math.min(fw - 1, u + m); a++) { const e = Math.hypot(a * 2 + 1 - px[i], b * 2 + 1 - py[i]); if (e < best[b * fw + a]) { best[b * fw + a] = e; id[b * fw + a] = i; } } }
      for (let k = 0; k < id.length; k++) if (id[k] >= 0 && best[k] < 12 * z) { near.push(k); who.push(id[k]); } }
    const away = Float32Array.from(near, (k) => D((k % fw) * 2 + 1, ((k / fw) | 0) * 2 + 1)); // distance to the letters there
    // the faces: a thin sheet on the texel grid, wells up in patches, runs down (thick parts faster), wanders a little and leaves over the edge
    const v0 = Math.max(1, Math.floor(top / 2)), v1 = Math.min(fh - 2, Math.ceil((top + H / scale) / 2)), rows = v1 - v0 + 1, face = new Float32Array(fw * rows), flow = new Float32Array(fw * rows), soft = new Float32Array(fw * rows), bend = new Int8Array(fw * rows), on = new Uint8Array(fw * rows), out = new Int32Array(fw * rows).fill(-1), wells = [], cells = [];
    { const at = new Map(near.map((k, i) => [k, who[i]])); for (let v = 1; v < rows - 1; v++) for (let u = 1; u < fw - 1; u++) { const k = v * fw + u; if (D(u * 2 + 1, (v + v0) * 2 + 1) > 0) continue; on[k] = 1; cells.push(k); const e = Math.sin(u * .13 / z + v * .05) + Math.sin(v * .16 / z + u * .031 + 2); bend[k] = e > .8 ? 1 : e < -.8 ? -1 : 0; const o = at.get((v + v0) * fw + u); if (o !== undefined) out[k] = o; } }
    function sheet(dt, rate) {
      if (cells.length && rnd() < dt * rate * cells.length / 60000 && wells.length < 60) { let k = cells[(rnd() * cells.length) | 0]; for (let q = 0; q < 5; q++) { const o = cells[(rnd() * cells.length) | 0]; if (o < k) k = o; } wells.push({ u: k % fw, v: (k / fw) | 0, r: (2.4 + rnd() * rnd() * 6) * z, t: .5 + rnd() * 1.6, a: 5 + rnd() * 5 }); }
      for (let c = wells.length - 1; c >= 0; c--) { const o = wells[c], m = Math.ceil(o.r); for (let j = -2; j <= 2; j++) for (let i = -m; i <= m; i++) { const k = (o.v + j) * fw + o.u + i; if (k > 0 && k < face.length && on[k]) face[k] = Math.min(1.3, face[k] + o.a * dt * Math.max(0, 1 - i * i / (o.r * o.r))); } if ((o.t -= dt) < 0) wells.splice(c, 1); }
      for (const k of cells) { const e = face[k] - .06; flow[k] = e > 0 ? e * Math.min(.6, 50 * z * e * dt) : 0; }
      for (const k of cells) { const q = flow[k]; if (q <= 0) continue; face[k] -= q; const t = k + fw, b = bend[k], a = b && on[t + b] ? q * .3 : 0; if (a) face[t + b] += a; if (on[t]) face[t] += q - a; else if (out[k] >= 0) f[out[k]] += (q - a) * .22 * z; }
      for (const k of cells) { const e = face[k]; if (e < .004) { face[k] = 0; continue; } const g = e * .045; if (on[k - 1]) { face[k - 1] += g; face[k] -= g; } if (on[k + 1]) { face[k + 1] += g; face[k] -= g; } face[k] -= face[k] * dt * .12; }
    }
    const threads = [], drops = [], bottom = top + H / scale, PI = Math.PI, ball = (v) => Math.cbrt(v * .75 / PI);
    const radius = (o, i) => Math.sqrt(o.v[i] / (PI * Math.max(o.L, 1) / SEG));
    function step(dt, rate, run) {
      // the film
      for (let c = rate * dt * z; c > 0; c--) { if (c < 1 && rnd() > c) break; const i = (rnd() * N) | 0, a = (1.2 + rnd() * 2.4) * (down(i) < -.5 ? .6 : 1); for (let j = -3; j <= 3; j++) { const k = i + j; if (k >= 0 && k < N) f[k] += a * Math.exp(-j * j * .3) * z; } }
      for (const [a, b] of ring) {
        for (let i = a; i < b; i++) { const j = i + 1 < b ? i + 1 : a, s = (ty[i] + ty[j]) * .5, o = s > 0 ? f[i] : f[j], e = Math.max(0, o - .45 * z), under = down(i) > 0 ? down(i) * 9 : down(i) * -45; q[i] = Math.max(-.4, Math.min(.4, 34 * e / z * s * dt / DS)) * e - Math.min(28, 5 + under) * (f[j] - f[i]) * dt; }
        for (let i = a; i < b; i++) { f[i] += q[i > a ? i - 1 : b - 1] - q[i]; if (down(i) < -.5) f[i] -= Math.max(0, f[i] - z) * dt * 3; } // what lies on top sinks in
      }
      // where it collects a thread begins
      for (let i = 0; i < N; i++) if (f[i] > hold[i] * z && down(i) > .5 && threads.length < 40 && threads.every((o) => Math.abs(o.x - px[i]) > (17 + hold[i] * 4) * z || Math.abs(o.y - py[i]) > 30 * z)) { if (D(px[i], py[i] + 12 * z) < 0 || D(px[i], py[i] + 26 * z) < 0) continue; const deep = py[i] > bottom - 70 * z; if (!deep && (hold[i] < 2.2 || [50, 75, 100].some((e) => D(px[i], py[i] + e * z) < 0))) continue; // inside the letters only few and short ones, so the word stays easy to read
        const side = (a) => { let e = 1; while (e < 6 && D(px[i] + a * (e + 2) * z, py[i] - 4 * z) < 0) e++; return (e - 1) * z; }; threads.push({ foot: [side(-1), side(1)], i, x: px[i], y: py[i], L: 2, s: 0, m: 60 * z * z * z, v: new Float32Array(SEG).fill(3 * z * z * z), g: .7 + rnd() * .6, big: 6 + rnd() * 3, w: (26 + rnd() * rnd() * 80) * (deep ? 1 : .5), far: deep ? .4 + rnd() * .6 : .2 }); }
      for (let c = threads.length - 1; c >= 0; c--) {
        const o = threads[c], [a, b] = ring.find((e) => o.i >= e[0] && o.i < e[1]); let got = 0;
        for (let j = -5; j <= 5; j++) { const k = o.i + j; if (k < a || k >= b) continue; const e = Math.max(0, f[k] - .5 * z) * Math.min(1, dt * 7); f[k] -= e; got += e; }
        o.v[0] += got * DS * o.w * z; // the film is a few px deep
        // it drains downwards, the thick into the thin less than the thin into the thick (that is what makes a neck)
        const len = Math.max(o.L, 2) / SEG; let thin = 99, at = 0;
        for (let i = 0; i < SEG; i++) { const r = radius(o, i), rn = i < SEG - 1 ? radius(o, i + 1) : ball(o.m); let e = o.v[i] * Math.min(.45, (4.2 * r / z * o.g + 13 * Math.max(0, 1 / Math.max(r, .4) - 1 / rn) * z) * dt / len * z * 1.6); if (i === 0 && o.L < 10 * z) e *= 1; o.v[i] -= e; if (i < SEG - 1) o.v[i + 1] += e; else o.m += e; }
        for (let i = 1; i < SEG; i++) { const r = radius(o, i); if (r < thin) { thin = r; at = i; } }
        const R = ball(o.m), hang = 2 * PI * 26000 * z * z * z * Math.min(thin + .7 * z, 4 * z), acc = 620 * z * o.g - hang / Math.max(o.m, 20) - o.s * 5;
        o.s += acc * dt; o.s = Math.max(-160 * z, Math.min(240 * z, o.s)); o.L += o.s * dt; if (o.L < 1.5) { o.L = 1.5; o.s = 0; }
        const far = run * o.far; if (o.L > far) { o.L += (far - o.L) * Math.min(1, dt * 3); o.s = Math.min(o.s, 0); for (let i = 2; i < SEG; i++) o.v[i] *= 1 - dt * 2; }
        const heavy = o.L > far * .96 && R > o.big * z; if (heavy) at = SEG - 3; // too heavy to hang on: no fat balls
        if ((heavy || thin < 1.05 * z) && o.L > R * 2.2 && o.L > 10 * z && !(o.rest > 0)) { // it tears: the lower part falls, the upper part springs back
          let low = o.m; for (let i = at; i < SEG; i++) low += o.v[i]; const cut = o.L * at / SEG; drops.push({ x: o.x, y: o.y + o.L, m: low, s: Math.max(o.s, 20), t: Math.min(o.L - cut, 46 * z) });
          let up = 0; for (let i = 0; i < at; i++) up += o.v[i]; o.L = Math.max(2, cut); o.m = up * .5 + 4 * z; o.v.fill(up * .5 / SEG + 4 * z * z * z); o.s = -60 * z; o.rest = .6;
        }
        o.age = (o.age || 0) + dt; o.rest -= dt; if (o.m < 24 * z * z * z && o.L < 3 && o.age > 1.5 && got < .002) threads.splice(c, 1);
      }
      for (let c = drops.length - 1; c >= 0; c--) {
        const o = drops[c]; o.s += (760 * z - o.s * 1.1) * dt; o.y += o.s * dt; o.t *= Math.exp(-dt * 13); if (o.y > bottom + run) o.m *= Math.exp(-dt * 14);
        const hit = o.y > o.y0 + 6 && D(o.x, o.y) < -1; o.y0 = o.y0 || o.y;
        if (hit) { let e = 1e9, k = 0; for (let i = 0; i < N; i++) { const l = Math.hypot(px[i] - o.x, py[i] - o.y); if (l < e) { e = l; k = i; } } for (let j = -4; j <= 4; j++) if (k + j >= 0 && k + j < N) f[k + j] += Math.min(1.6 * z, o.m / 260) * Math.exp(-j * j * .15); }
        if (hit || o.m < 14 || o.y > h - 6) drops.splice(c, 1);
      }
    }
    const put = (x, y0, y1, R, r, foot) => { // a body of revolution around x: r(y) = its radius
      const m = R + 8, u0 = Math.max(0, Math.floor((x - m) / 2)), u1 = Math.min(fw - 1, Math.ceil((x + m) / 2)), v0 = Math.max(0, Math.floor((y0 - 8) / 2)), v1 = Math.min(fh - 1, Math.ceil((y1 + R + 8) / 2));
      for (let v = v0; v <= v1; v++) { const y = v * 2 + 1, b = r(y), wide = foot ? Math.exp((y0 - y) / (7 * z)) * (y < y0 ? 0 : 1) : 0; for (let u = u0; u <= u1; u++) { const X = u * 2 + 1 - x, a = foot ? b + wide * foot[X < 0 ? 0 : 1] : b, k = v * fw + u, e = Math.hypot(X, y - y1) - R, g = y < y0 ? Math.hypot(X, y - y0) - a : y < y1 ? Math.abs(X) - a : 99, s = 6 * z, c = Math.max(0, 1 - Math.abs(e - g) / s), n = Math.min(e, g) - c * c * s * .25, o = F[k], t = Math.max(0, 1 - Math.abs(n - o) / s); F[k] = Math.min(n, o) - t * t * s * .25; } }
    };
    function paint() {
      F.fill(FAR); E.fill(0);
      { const o = v0 * fw; let a = face, b = soft; for (const j of [1, 2, 3, 1]) { // softened, so the runs have round shoulders and no creases
        for (const k of cells) { const e = a[k], g = j * fw; b[k] = e * .32 + ((on[k - j] ? a[k - j] : e) + (on[k + j] ? a[k + j] : e) + (k >= g && on[k - g] ? a[k - g] : e) + (on[k + g] ? a[k + g] : e)) * .17; }
        a = b; b = b === soft ? flow : soft; } for (const k of cells) E[k + o] = a[k]; }
      for (let k = 0; k < near.length; k++) F[near[k]] = away[k] - (f[who[k]] - .5 * z);
      for (const o of threads) { const R = ball(o.m); put(o.x, o.y, o.y + o.L, R, (y) => { const e = (y - o.y) / o.L * SEG - .5, i = Math.max(0, Math.min(SEG - 1, Math.floor(e))), j = Math.min(SEG - 1, i + 1), a = Math.min(R * 1.2, radius(o, i)), b = Math.min(R * 1.2, radius(o, j)); return a + (b - a) * Math.max(0, Math.min(1, e - i)) + R * .62 * Math.exp((y - o.y - o.L) / (R * 1.1)); }, o.foot); }
      for (const o of drops) { const R = ball(o.m), t = o.t + Math.min(R * 1.1, o.s * .012); put(o.x, o.y - t, o.y, R, (y) => { const e = Math.max(0, 1 - (o.y - y) / (t + 1)); return R * .9 * e * Math.sqrt(e) + .6; }); }
    }
    return { F, E, fw, fh,
      to(t, rate, run) {
        let n = Math.floor((t - clock) * 60); if (n < 0 || n > 8) { clock = t; n = n < 0 ? 0 : 8; } else clock += n / 60;
        for (let i = Math.round(n * (2 + Math.min(3, rate / 200))); i > 0; i--) step(1 / 120, rate, run); if (n) { for (let i = Math.max(1, Math.round(n * .5 * (1 + Math.min(1, rate / 400)))); i > 0; i--) sheet(1 / 30, Math.max(rate, 60)); paint(); } return n > 0;
      } };
  }
  // Text as poured gold (its distance field is a little coarser than the canvas: that is enough and faster). The canvas is w x h; the text is drawn by draw(ctx) and lies between y = top and y = bottom of it.
  function word({ w, h, scale: full = 1, top, bottom, draw, size = 1 }) {
    const scale = full * .78, W = Math.round(w * scale), H = Math.round((bottom - top) * scale); if (!(W > 4 && H > 4) || W * H > 3e6) return null;
    const c2 = document.createElement("canvas"); c2.width = W; c2.height = H; const x = c2.getContext("2d", { willReadFrequently: true });
    x.scale(scale, scale); x.translate(0, -top); x.fillStyle = "#fff"; x.textBaseline = "alphabetic"; draw(x);
    const px = x.getImageData(0, 0, W, H).data, a = distance(px, W, H, true), b = distance(px, W, H, false);
    let d = a; for (let i = 0; i < d.length; i++) d[i] = (b[i] - a[i]) / scale; for (let i = 0; i < 3; i++) d = blur(d, W, H); let g = d; for (let i = 0; i < 3; i++) g = blur(g, W, H);
    for (let y = 0; y < H; y++) for (let X = 0; X < W; X++) {
      const i = y * W + X, dx = X && X < W - 1 ? g[i + 1] - g[i - 1] : 0, dy = y && y < H - 1 ? g[i + W] - g[i - W] : 0, len = Math.hypot(dx, dy) || 1, k = Math.min(1, len * scale) / len;
      px[i * 4] = (Math.max(-12, Math.min(12, d[i])) / 24 + .5) * 255; px[i * 4 + 1] = (Math.max(-200, Math.min(200, d[i])) / 400 + .5) * 255; px[i * 4 + 2] = (dx * k * .5 + .5) * 255; px[i * 4 + 3] = (dy * k * .5 + .5) * 255;
    }
    const r = gl(Math.round(w * full), Math.round(h * full), FS_WORD); if (!r) return null; const G = r.g, liquid = fluid({ d: g, W, H, scale, top, w, h, z: size });
    texture(G, W, H, new Uint8Array(px.buffer)); G.uniform2f(r.U("s"), w, h); G.uniform2f(r.U("band"), top, bottom); G.uniform1f(r.U("bv"), 4.6 * size); G.uniform1f(r.U("px"), full);
    // the liquid as a second texture: real numbers where the card can, else 8 bits
    const fine = G.getExtension("OES_texture_float") && G.getExtension("OES_texture_float_linear"), n2 = liquid.F.length, data = fine ? new Float32Array(n2 * 2) : new Uint8Array(n2 * 2); G.activeTexture(G.TEXTURE1); texture(G, 1, 1, new Uint8Array(4)); G.pixelStorei(G.UNPACK_ALIGNMENT, 1);
    const pour = () => { // red = distance to the liquid, alpha = how thick it is on the faces
      for (let i = 0; i < n2; i++) { const a = liquid.F[i], b = liquid.E[i]; data[i * 2] = fine ? a : Math.max(0, Math.min(255, a * 6 + 100)); data[i * 2 + 1] = fine ? b : Math.min(255, b * 64); }
      G.texImage2D(G.TEXTURE_2D, 0, G.LUMINANCE_ALPHA, liquid.fw, liquid.fh, 0, G.LUMINANCE_ALPHA, fine ? G.FLOAT : G.UNSIGNED_BYTE, data);
    };
    pour(); G.uniform1i(r.U("f"), 1); G.uniform4f(r.U("fl"), 1 / liquid.fw, 1 / liquid.fh, fine ? 1 : 42.5, fine ? 0 : .392);
    const uL = r.U("l"), uT = r.U("t"); r.cv.style.cssText = `width:${w}px;height:${h}px`;
    return { canvas: r.cv,
      // light 0..1, time in s, run = how far below the letters the gold gets in px, rate = how much of it wells up
      draw(l, t = 0, run = 0, rate = 30) {
        if (G.isContextLost()) return false; if (liquid.to(t, rate, run)) pour();
        G.uniform1f(uL, l); G.uniform1f(uT, t); G.drawArrays(G.TRIANGLES, 0, 3); return true;
      }, free() { G.getExtension("WEBGL_lose_context")?.loseContext(); } };
  }
  // a number that counts: its signs are cast once, side by side, then copied into place; the gold keeps moving
  function number({ font, px, scale = 1.3 }) {
    const SIGNS = "0123456789,.", c = document.createElement("canvas").getContext("2d"); c.font = new String(font);
    const f = c.measureText("0"), wide = [...SIGNS].map((q) => c.measureText(q).width), P = 12, cap = f.actualBoundingBoxAscent, base = P + cap, below = Math.round(px * .34), at = {}; let w = P;
    [...SIGNS].forEach((q, i) => { at[q] = [w, wide[i]]; w += wide[i] + P * 2; });
    const h = base + below + 30, m = word({ w, h, scale, top: 0, bottom: base + P + Math.round(px * .14), size: px / 175, draw: (x) => { x.font = new String(font); for (const q of SIGNS) x.fillText(q, at[q][0], base); } }); if (!m) return null;
    const cv = document.createElement("canvas"), H = Math.round(h * scale); let now = "", list = [];
    const copy = () => { const x = cv.getContext("2d"); x.clearRect(0, 0, cv.width, H); for (const [q, X] of list) { const W = (at[q][1] + P * 2) * scale; x.drawImage(m.canvas, (at[q][0] - P) * scale, 0, W, H, X * scale, 0, W, H); } };
    return { canvas: cv, pad: P, base, can: (t) => [...t].every((q) => q in at),
      set(t) { if (t === now) return; now = t; list = []; let X = 0; for (const q of t) { if (!at[q]) return; list.push([q, X]); X += at[q][1]; } cv.width = Math.ceil((X + P * 2) * scale); cv.height = H; cv.style.width = `${cv.width / scale}px`; cv.style.height = `${H / scale}px`; copy(); },
      draw(l, t, run, rate) { if (!m.draw(l, t, run, rate)) return false; copy(); return true; }, free: m.free };
  }
  const sheets = new Map();
  function sheet(w, h, l = 2) {
    const key = [w, h, l].join(); if (sheets.has(key)) return sheets.get(key);
    const r = gl(w, h, FS_SHEET); if (!r) return null;
    r.g.uniform1f(r.U("l"), l); r.g.uniform1f(r.U("t"), 4); r.g.drawArrays(r.g.TRIANGLES, 0, 3);
    const url = r.cv.toDataURL("image/webp", .92); r.g.getExtension("WEBGL_lose_context")?.loseContext();
    sheets.set(key, url); return url;
  }
  window.__vcMetal = { word, number, sheet };
})();
