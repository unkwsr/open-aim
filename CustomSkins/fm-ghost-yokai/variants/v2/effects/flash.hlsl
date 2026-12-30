float bruit(float2 p){return image.SampleLevel(imageSampler,frac(p),0).r;}
float3 versEcran(float3 c){return lerp(c*12.92,1.055*pow(max(c,1e-5),1./2.4)-.055,step(.0031308,c));}
float4 skinFlash(float2 q){
 float t=params.x,ads=params.y,al=params.z;q/=(ads>.5?.62:1)*(.95+.1*al);
 float2 e=q/float2(ads>.5?1:.62,1);float r=length(e),a=atan2(e.y,e.x);float R=20+15*(1-pow(1-saturate(t*1.6),2)),fin=1-smoothstep(.35,1,t);
 float cote=ads>.5?1:.30+.70*smoothstep(-.5,.7,-e.x/max(r,.01));
 float w=2.3*(.6+.8*bruit(float2(a*.16+al,.3+al)));float an=exp(-pow((r-R)/w,2))*cote,ha=exp(-pow((r-R)/10,2))*.38*cote+.30*exp(-r*r/500)*(1-smoothstep(0,.35,t));
 float p=pow(bruit(float2(a*.45+al*3.7,al*.61)),2);float lo=R+4+62*p*(.5+t);float d=smoothstep(.30,.52,p+.18)*smoothstep(R-3,R+3,r)*(1-smoothstep(lo*.72,lo,r))*.85;
 float3 c=float3(1,0.3024,0.6839999999999999)*(an*.95+ha*.6)+float3(1,1,1)*an*an*.22;
 c*=1-.8*d*(1-an);return float4(versEcran(saturate(c))*fin,saturate(d*fin));}
