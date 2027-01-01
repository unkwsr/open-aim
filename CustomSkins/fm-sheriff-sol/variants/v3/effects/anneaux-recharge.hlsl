cbuffer Frame:register(b0){float4x4 projection,mir0,mir1;float4 tint,timing;};
static const float MIR=determinant((float3x3)mir0)<0.?-1.:1.;static const float4x4 MIRF={MIR,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},modelView=mul(MIRF,mir0),normalView=mul(MIRF,mir1);
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float3 q:TEXCOORD1;};
float3 srgb(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float hs(float2 p){return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);}
float vn(float2 p){float2 a=floor(p),f=frac(p);f=f*f*(3.-2.*f);return lerp(lerp(hs(a),hs(a+float2(1,0)),f.x),lerp(hs(a+float2(0,1)),hs(a+1.),f.x),f.y);}
float fb(float2 p){return vn(p)*.55+vn(p*2.1+3.7)*.3+vn(p*4.3+9.1)*.15;}
#define COUL float3(.32,.28,1.)
static const float A=.52,B=1.34;
P vs_droite(V v){P o;float k=v.p.z;float t=saturate((timing.x-A)/(B-A));float R=13.5*lerp(1.06,.86,t)*(1.-k*.07);float2 u=v.uv*R;
 float3 q=float3(-8.+k*.9+dot(v.uv,float2(sin(k*1.7+t*2.2),cos(k*1.7+t*2.2)))*(1.3-.3*k),u.x,u.y-1.4);
 o.p=mul(projection,mul(modelView,float4(q,1)));o.uv=v.uv;o.q=float3(k,(timing.x-A)/(B-A),0);return o;}
float4 ps_main(P i):SV_TARGET{float t=i.q.y;if(t<0.||t>1.)discard;float r=length(i.uv),k=i.q.x;float a=atan2(i.uv.y,i.uv.x)/6.2831853+.5;
 float tour=frac(a-t*(2.3+k*.3)-k*.31);float lon=lerp(.35,1.15,smoothstep(0.,.28,t))*(1.-.55*smoothstep(.72,1.,t));float q=smoothstep(1.-lon,1.02,tour)*smoothstep(0.,.06,t);q*=1.-smoothstep(.93,1.,tour);q=max(q,.5*smoothstep(.85,1.1,lon));
 float o=.012*sin(a*12.566+k*2.+t*5.);float l1=exp(-pow((r-.80-o)/.045,2.)),l2=.9*exp(-pow((r-.70+o*1.6)/.022,2.)),l3=.8*exp(-pow((r-.895-o*.7)/.016,2.)),h=.30*exp(-pow((r-.79)/.11,2.));
 float n=fb(float2(a*8.+k*7.,r*22.));float s=lerp(.55,1.25,n);float f=max(max(l1,h),max(l2,l3))*q*s*(1.-smoothstep(.86,1.,t));
 float3 lum=COUL*1.4*(.4+f)+(.75+COUL*.25)*pow(saturate(f),1.6)*.8;
 if(f<.03)discard;return float4(srgb(saturate(lum)),saturate(f*1.9));}
P vs_main(V v){P o=vs_droite(v);o.p.x*=MIR;return o;}
