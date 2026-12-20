cbuffer Frame:register(b0){float4x4 projection,modelView,normalView;float4 tint,timing;};
struct V{float3 p:POSITION;float3 n:NORMAL;float2 uv:TEXCOORD0;};
struct P{float4 p:SV_POSITION;float2 uv:TEXCOORD0;float k:TEXCOORD1;};
static const float3 track[48]={float3(0.281867,-0.600987,-0.448124),
float3(0.271763,-0.600428,-0.478978),
float3(0.243405,-0.590806,-0.559644),
float3(0.199995,-0.555630,-0.668582),
float3(0.147241,-0.484442,-0.775879),
float3(0.087581,-0.352341,-0.869178),
float3(0.057429,-0.148041,-0.918892),
float3(0.088581,0.058217,-0.893755),
float3(0.147666,0.190395,-0.819211),
float3(0.199424,0.254552,-0.721080),
float3(0.240365,0.271356,-0.598131),
float3(0.257548,0.237382,-0.472619),
float3(0.246215,0.160079,-0.369921),
float3(0.211977,0.055944,-0.311070),
float3(0.167955,-0.054170,-0.306208),
float3(0.130082,-0.153235,-0.350649),
float3(0.103298,-0.226160,-0.432372),
float3(0.080165,-0.257207,-0.537017),
float3(0.056869,-0.236797,-0.647469),
float3(0.043349,-0.164898,-0.741816),
float3(0.047362,-0.065406,-0.794990),
float3(0.063906,0.022051,-0.807705),
float3(0.080347,0.067611,-0.804399),
float3(0.092984,0.083802,-0.802417),
float3(0.106953,0.097060,-0.799788),
float3(0.119579,0.107838,-0.797465),
float3(0.126196,0.115067,-0.795194),
float3(0.132786,0.129830,-0.784417),
float3(0.141881,0.147682,-0.765422),
float3(0.145355,0.150914,-0.756134),
float3(0.129398,0.110140,-0.790350),
float3(0.125324,0.098157,-0.794268),
float3(0.122452,0.087489,-0.791555),
float3(0.118763,0.073853,-0.787627),
float3(0.114486,0.058402,-0.783222),
float3(0.109805,0.042510,-0.778679),
float3(0.104977,0.027287,-0.774643),
float3(0.100240,0.014230,-0.771770),
float3(0.095912,0.004494,-0.770483),
float3(0.098288,-0.005029,-0.772626),
float3(0.108853,-0.016681,-0.777130),
float3(0.119675,-0.028378,-0.781053),
float3(0.129693,-0.040202,-0.784373),
float3(0.141033,-0.051096,-0.787484),
float3(0.146777,-0.060496,-0.790862),
float3(0.146874,-0.068451,-0.796302),
float3(0.146930,-0.074424,-0.803318),
float3(0.146994,-0.078143,-0.810994)};
#define LAST 47.0
#define LENGTH 0.1030
float3 atTime(float t){
 float s=clamp(t*60.,0.,LAST-.001);
 int n=(int)s;float f=frac(s);
 float3 a=track[max(0,n-1)], b=track[n],c=track[n+1],d=track[min((int)LAST,n+2)];
 return b+.5*f*((c-a)+f*((2.*a-5.*b+4.*c-d)+f*(3.*(b-c)+d-a)));
}
P vs_main(V v){
 P o;float t=timing.x,u=v.uv.x,w=v.uv.y;
 float past=t-u*LENGTH;
 float3 delta=atTime(past)-atTime(t);
 float4 q=mul(modelView,float4(0.,0.,0.,1.));
 q.xyz+=delta;
 float3 vel=atTime(past+.008)-atTime(past-.008);
 float2 d=vel.xy-vel.z*q.xy/min(q.z,-.08);
 float speed=smoothstep(.014,.085,length(d));
 float2 side=normalize(float2(-d.y,d.x)+float2(1.e-7,0.));
 q.xy+=side*w*(.018+.023*speed)*(1.-.68*u);
 o.p=mul(projection,q);
 o.uv=v.uv;o.k=speed*smoothstep(.0,.05,past);return o;
}
float4 ps_main(P i):SV_TARGET{
 float w=abs(i.uv.y),u=i.uv.x;
 float spine=exp(-w*12.);
 float glow=pow(saturate(1.-w),1.45);
 float a=(.29*glow+.21*spine)*(1.-smoothstep(.0,.94,u))*timing.z*i.k;
 return float4(tint.rgb+float3(.28,.13,.02)*spine,a);
}
