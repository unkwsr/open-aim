static const float3 neon=float3(1.0,0.36,0.035), heat=float3(1.0,0.52,0.12);
float gate(float t,float a,float b,float edge){return smoothstep(a,a+edge,t)*(1.-smoothstep(b-edge,b,t));}
float4 skinShade(Pixel i,float4 base){
 float e=skinTimes.x, q=skinState.y,r=skinTimes.y,shot=skinTimes.z;
 float shotHeat=gate(shot,-.015,.235,.067);
 float spin=max(gate(q,.11,4.53,.19),gate(e,.018,.77,.17));
 float pulse=max(gate(r,.19,1.94,.18),gate(q,4.60,6.97,.23));
 float spinout=max(gate(r,1.49,1.98,.13),gate(q,6.13,7.82,.24));
 float3 p=i.localPos;
 float3 V=normalize(-i.p),N=normalize(i.n);
 float rim=pow(saturate(1.-abs(dot(V,N))),2.8);
 float3 c=base.rgb;
 float layer=skinState.x;
 float cyl=1.-smoothstep(2.1,3.68,abs(p.x-9.75));
 float charge=max(spin,max(spinout,pulse*.54));
 float3 hue=lerp(neon,heat,shotHeat);
 float fire=shotHeat*smoothstep(13.,31.,p.x);
 float sweep=exp(-abs(p.x-(35.-frac(viewTime.x*2.5)*29.))*.47)*charge;
 float glint=pow(saturate(dot(normalize(V+float3(-.41,.71,.18)),N)),19.);
 if(layer<1.5){
  float glass=saturate(c.g*.64+c.r*.27+c.b*.38);
  float stripe=smoothstep(.49,.84,max(c.r,max(c.g,c.b)));
  float3 smoked=lerp(float3(.065,.057,.066),float3(.28,.29,.32),glass);
  c=smoked+.39*c+rim*.15+glint*.34;
  float intensity=(.016+.092*glass)+(.065+.48*glass)*charge+.24*sweep;
  c+=neon*intensity+stripe*(.22+.26*charge)+heat*fire*.96;
  c+=neon*(.11+.19*pulse)*cyl;
 }else if(layer<2.5){
  float sight=smoothstep(10.2,10.9,p.z);
  c=hue*(.31+.6*sight+.47*charge)+.058+charge*.11;
 }else{
  float spec=pow(saturate(dot(N,normalize(V+float3(.22,.82,-.12)))),28.);
  float metal=smoothstep(.12,.45,max(c.r,c.b));
  c=c*1.16+.022+(glint*.24+spec*.31+rim*.096)*(.4+.6*metal);
  float ins=cyl*pulse;
  if(layer<3.5)c+=neon*(.028+.24*charge+.28*sweep);
  c+=neon*ins*(.07+.25*rim)+neon*ins*.46*exp(-19.*abs(p.x-9.6))+heat*fire*.35;
  float seam=smoothstep(.68,.96,abs(normalize(i.localNrm).x))*cyl;
  c+=neon*(pulse*.19+spinout*.17)*seam;
  if(layer>4.5)c+=neon*.15*pulse;
 }
 return float4(c,base.a);
}


