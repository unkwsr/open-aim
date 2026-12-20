// One additive draw for all three edges. Blade-local coordinates in cm.
import {AdditiveBlending,BufferGeometry,Color,DoubleSide,Float32BufferAttribute,Mesh,PlaneGeometry,ShaderMaterial} from '/studio/vendor/three.module.js';

export function createLegionGlow(bone, rgb) {
  if (!bone || !rgb) return null;
  const positions=[], other=[], uv=[], indices=[];
  const tip=[44.3,0,-.8], corner=[39.65,0,-8.05];
  for (const [a,b] of [[[1.3,0,-11.32],corner],[corner,tip],[[5,0,-.78],tip]]) {
    const i=positions.length/3;
    for(const end of [0,1])for(const side of [-1,1]){
      positions.push(...(end?b:a));
      other.push(...(end?a:b));
      uv.push(end,side);
    }
    indices.push(i,i+1,i+2,i+1,i+3,i+2);
  }
  const geometry=new BufferGeometry();
  geometry.setAttribute('position',new Float32BufferAttribute(positions,3));
  geometry.setAttribute('opposite',new Float32BufferAttribute(other,3));
  geometry.setAttribute('uv',new Float32BufferAttribute(uv,2));
  geometry.setIndex(indices);
  const uniforms={tint:{value:new Color(...rgb)},clock:{value:0},energy:{value:1}};
  const material=new ShaderMaterial({
    transparent:true,blending:AdditiveBlending,depthWrite:false,side:DoubleSide,
    toneMapped:false,uniforms,
    vertexShader:`
      attribute vec3 opposite;
      varying vec2 vBlade;
      void main(){
        vec4 p=modelViewMatrix*vec4(position,1.);
        vec3 ray=mat3(modelViewMatrix)*(opposite-position)*(1.-2.*uv.x);
        vec2 across=vec2(-ray.y,ray.x);
        across/=max(length(across),.00001);
        float unit=length(modelViewMatrix[0].xyz);
        p.xy+=across*unit*3.4*uv.y;
        vBlade=vec2(position.x,uv.y);
        gl_Position=projectionMatrix*p;
      }`,
    fragmentShader:`
      uniform vec3 tint;
      uniform float clock,energy;
      varying vec2 vBlade;
      void main(){
        float x=vBlade.x, y=abs(vBlade.y);
        float band=fract(x/62.-clock*.54);
        float sweep=exp(-115.*(band-.5)*(band-.5));
        float tip=smoothstep(38.,44.3,x);
        float rim=exp(-y*17.);
        float halo=exp(-y*y*5.)*(1.-smoothstep(.72,1.,y));
        float power=energy*smoothstep(2.,14.,x)*(.78+.45*sweep+.28*tip);
        vec3 glow=sqrt(tint)*(.38*rim+.24*halo)+vec3(.13*rim);
        gl_FragColor=vec4(glow*power,1.);
      }`
  });
  material.forceSinglePass=true;
  const mesh=new Mesh(geometry,material);
  mesh.name='Legion blade aura';
  mesh.frustumCulled=false;
  mesh.renderOrder=4;
  bone.add(mesh);
  return {
    update(frame,visible){
      // aemondir-inspect-glow-v1 (16 Dec 2026): the aura shows only while inspecting (was always on).
      const t=frame.seconds??0;
      const last=frame.melee?.at(-1);
      const since=last?.inspect?t-last.at:-1;
      const inspect=since>=0&&since<4.167;
      mesh.visible=visible&&!frame.hidden&&inspect;
      if(!mesh.visible)return;
      const fade=Math.min(1,since/.25)*Math.min(1,(4.167-since)/.5);
      const pulse=.94+.115*Math.sin(t*3.1);
      uniforms.clock.value=t%50;
      uniforms.energy.value=pulse*1.42*fade*(1-.62*(frame.adsBlend||0));
    },
    dispose(){bone.remove(mesh);geometry.dispose();material.dispose();}
  };
}

// Local, view-space flash. The animated muzzle supplies the center and scale.
export function createSkinFlash(muzzle, rgb, name='Legion') {
  if (!muzzle || !rgb) return null;
  const uniforms = {
    tint: {value:new Color(...rgb)}, life: {value:0},
    turn: {value:0}, focus: {value:0}
  };
  const geometry = new PlaneGeometry(2,2);
  const material = new ShaderMaterial({
    uniforms, transparent:true, blending:AdditiveBlending, depthWrite:false,
    toneMapped:false,
    vertexShader:`
      varying vec2 coord;
      uniform float life, focus;
      void main(){
        coord=position.xy;
        vec4 center=modelViewMatrix[3];
        float size=length(modelViewMatrix[0].xyz)*14.0;
        size*=mix(1.,.52,focus)*(.73+.38*smoothstep(0.,.32,life));
        center.xy+=coord*size;
        gl_Position=projectionMatrix*center;
      }`,
    fragmentShader:`
      varying vec2 coord;
      uniform float life, turn, focus;
      uniform vec3 tint;
      void main(){
        float r=length(coord);
        float a=atan(coord.y,coord.x+.00001)+turn;
        float fall=1.-smoothstep(.65,1.,r);
        float burn=1.-smoothstep(.02,.65,life);
        float beam=pow(max(0.,cos(a*5.+r*2.-life*3.)),12.);
        float flare=pow(max(0.,cos(a*8.-r*4.+life*6.)),24.);
        float core=exp(-r*r*58.)*burn;
        float sparks=fall*(beam*.96+flare*.44)*exp(-r*1.8)*burn;
        float glow=exp(-r*r*6.)*pow(1.-life,2.);
        float arc=pow(.5+.5*cos(a*3.-r*10.+life*9.),4.);
        float ring=arc*exp(-120.*pow(abs(r-.13-.60*life),2.))*(1.-life);
        vec3 light=sqrt(tint)*(1.12*glow+sparks+.48*ring)+vec3(.95*core);
        gl_FragColor=vec4(light*mix(1.,.48,focus),1.);
      }`
  });
  const mesh=new Mesh(geometry,material);
  mesh.name=name+' muzzle flash';
  mesh.visible=false;
  mesh.frustumCulled=false;
  mesh.renderOrder=5;
  muzzle.add(mesh);
  return {
    update(frame,visible){
      const shot=frame.shots?.at(-1);
      const age=frame.seconds-shot;
      mesh.visible=!!visible&&!frame.hidden&&age>=0&&age<.092;
      if(!mesh.visible)return;
      uniforms.life.value=age/.092;
      uniforms.turn.value=(shot*61.7)%(2*Math.PI);
      uniforms.focus.value=Math.min(1,Math.max(0,frame.adsBlend||0));
    },
    dispose(){muzzle.remove(mesh);geometry.dispose();material.dispose();}
  };
}
