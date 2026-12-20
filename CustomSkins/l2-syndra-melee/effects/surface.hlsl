// Signed tangent magnitude carries the palette index on the crystal layer.
float4 skinShade(Pixel i,float4 base) {
 if(skinState.x<2.5) return base;
 float k=1.+round((abs(i.t.w)-1.)*1000.);
 float3 c=k<1.5?float3(.79,.86,1.):k<2.5?float3(1.,.014,.054):k<3.5?float3(1.,.58,.21):float3(.74,.205,1.);
 float3 deep=k<1.5?float3(.12,.14,.23):k<2.5?float3(.168,.005,.019):k<3.5?float3(.31,.135,.052):float3(.126,.043,.31);
 float3 p=i.localPos;
 float u=saturate((length(p.yz)-16.)/35.);
 float3 N=normalize(i.n),V=normalize(-i.p);
 float3 F=normalize(cross(ddx(i.p),ddy(i.p)));
 float edge=pow(1.-saturate(abs(dot(N,V))),2.);
 float facet=abs(dot(F,normalize(float3(.32,.81,.47))));
 float spec=pow(abs(dot(F,normalize(V+float3(-.26,.72,.58)))),17.);
 float t=viewTime.x;
 float age=skinTimes.z;
 float swing=step(0.,age)*smoothstep(.045,.165,age)*(1.-smoothstep(.255,.44,age));
 float show=step(0.,skinState.y);
 float wave=sin(15.*u-5.*t+.3*p.y);
 float vein=pow(saturate(1.-abs(.52*p.x+.22*wave)),5.);
 float sweep=exp(-55.*pow(abs(u-frac(.8*max(0.,skinState.y))),2.))*show;
 float body=smoothstep(.05,.225,u)*(1.-.98*smoothstep(.34,.91,u));
 float f=sin(dot(p,float3(.96,.84,.67))+wave+.81*t)*sin(dot(p,float3(1.6,-1.05,.69))-.7*t);
 float glow=body*(.17+.48*facet+.31*vein+.09*wave+.16*f+.22*sweep+.16*swing);
 glow*=k<1.5?.78:k<2.5?.9:1.05;
 float3 rgb=.24*base.rgb+deep*(.25+.59*facet)+c*glow;
 rgb+=edge*(c*.12+.022)+spec*(.46+.14*swing)+c*.065*vein*body;
 return float4(rgb,1.);
}