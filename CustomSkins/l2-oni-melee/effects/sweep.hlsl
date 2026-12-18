#define SWEEP 1
cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct InV{float3 pos:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct OutV{float4 pos:SV_POSITION;float2 uv:TEXCOORD0;float layer:TEXCOORD1;};
OutV vs_main(InV v){
 OutV o; float u=v.uv.x,w=v.uv.y;

 float t=timing.x;
 float side=v.n.x;
 float strand=v.n.y;
 float3 q;
 #ifdef SWEEP
 float rise=smoothstep(.0,.126,t);
 float release=smoothstep(.166,.32,t);
 float f=release*.53+u*(1.-.53*release);
 float s=f*(.31+1.35*rise);
 float r=25.5+w*(14.-6.*f)+f*2.4;
 q=float3(side*(3.7-1.4*f),-5.-r*sin(s)*.69,r*cos(s)+.8+4.*f);
 #else
 float a=6.*u-3.8*t;
 float wave=sin(a+strand*1.45)+.28*sin(11.*u+5.*t);
 float width=(.26+2.24*sin(3.14159*u))*(strand<.5?1.:strand<1.5?.28:.53);
 float bend=strand<.5?0.:strand<1.5?1.:-1.;
 q=float3(side*(4.65+4.45*u+5.05*sin(3.14*u)),-9.22+11.3*u+.65*wave*u,-.05+1.1*u+5.25*u*u*u);
 q.x+=side*(.65*wave*u+.7*bend*sin(4.*u));
 q.z+=bend*(1.46*sin(4.7*u+.25)+.39*wave)+w*width*.87;
 q.y-=.88*w*width+.54*sin(4.*u)*bend;
 #endif
 o.pos=mul(projection,mul(modelView,float4(q.yzx,1.)));
 o.uv=float2(u,w);o.layer=strand;return o;
}
float4 ps_main(OutV p):SV_TARGET{
 float u=p.uv.x,w=p.uv.y;
 #ifdef SWEEP
 float f=timing.x;
 float arc=w+.072*sin(4.*u+14.*f);
 float strands=exp(-65.*abs(arc-.68))+.6*exp(-92.*abs(arc+.48));
 float shape=pow(saturate(1.-u),.86)*(1.-smoothstep(.29,1.,abs(w)));
 float flow=.5+.5*sin(13.*arc+u*5.-f*9.);
 float a=timing.z*shape*(.51+.09*flow+.42*strands)*smoothstep(.0,.042,u+.025);
 return float4(.012+.19*strands,1.,.235+.18*flow,a);
 #else
 float k=saturate(1.-abs(w));
 float flow=.5+.5*sin(13.*u-5.*timing.x+2.*w);
 float a=smoothstep(.0,.084,u)*(1.-smoothstep(.52,1.,u))*pow(k,.63);
 float3 c=lerp(float3(.49,1.,.26),float3(.026,1.,.39),smoothstep(.14,.49,u));
 float layer=p.layer<.5?.57:p.layer<1.5?.48:.30;
 return float4(c,a*(layer+.14*flow));
 #endif
}