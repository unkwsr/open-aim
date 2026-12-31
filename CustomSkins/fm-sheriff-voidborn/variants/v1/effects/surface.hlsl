#define midasMode float4(0,0,0,0)
#define midasScroll float4(0,0,0,0)
#define reconCamo float4(0,0,0,0)
#define kuronami float4(0,0,0,0)
#define champsParams float4(0,0,0,0)
#define champions_source_emission(a,b,c,d,e,f,g) float3(0,0,0)
#define soulstrife_emission(a,b,c,d) (d)
#define gaia_blue_emission(a,b,c,d) float3(0,0,0)
#define apply_kuronami_after_lighting(a,b,c,d) (a)
#define apply_champions_blade(a,b) (a)
float3 lin(float3 c){return lerp(c/12.92,pow(max((c+.055)/1.055,0),2.4),step(.04045,c));}
static const float3 cS=float3(0.02,0,0.13),cM=float3(0.25,0.03,0.98),cH=float3(0.46,0.16,1),cN=float3(0.004,0.002,0.012);
float hs(float3 p){return frac(sin(dot(p,float3(12.9898,78.233,37.719)))*43758.5453);}
float vn(float3 p){float3 a=floor(p),f=frac(p);f=f*f*(3-2*f);
 return lerp(lerp(lerp(hs(a),hs(a+float3(1,0,0)),f.x),lerp(hs(a+float3(0,1,0)),hs(a+float3(1,1,0)),f.x),f.y),lerp(lerp(hs(a+float3(0,0,1)),hs(a+float3(1,0,1)),f.x),lerp(hs(a+float3(0,1,1)),hs(a+1),f.x),f.y),f.z);}
float3 rampe(float x){return x<.5?lerp(lin(cS),lin(cM),saturate(x*2)):lerp(lin(cM),lin(cH),saturate(x*2-1));}
float pic2(float t,float a,float b,float c,float d){return t<0?0:smoothstep(a,b,t)*(1-smoothstep(c,d,t));}
float tir(){float tf=skinTimes.z;[unroll]for(int j=0;j<4;j++){float s=skinShots[j];if(s>=0&&(tf<0||s<tf))tf=s;}return tf;}
float ggx(float nh,float a){float d=nh*nh*(a*a-1)+1;return a*a/(d*d+1e-5);}
// Metal officiel : presque noir, reflets doux d'une lumiere haute a gauche ; iris selon l'angle de vue.
float3 metal(Pixel i,float3 V,float ir){
 float3 n=sample_normal(i);if(dot(n,V)<0)n=-n;float nv=saturate(dot(n,V));float3 a=lin(colorMap.Sample(materialSampler,i.uv).rgb),o=ormMap.Sample(materialSampler,i.uv).rgb,d=iridescenceMask.Sample(materialSampler,i.uv).rgb;
 a=max(lerp(dot(a,float3(.33,.34,.33)),a,lerp(1.4,0.7,smoothstep(.12,.35,max(a.r,max(a.g,a.b))))),0);float ro=clamp(o.g,.22,1),al=ro*ro,m=o.b;float3 up=normalize(skyUp.xyz),L=normalize(float3(-.55,.62,.55)),L2=normalize(float3(.75,.35,.45));
 float lu=dot(a,float3(.3,.5,.2));float3 F0=lerp(.05,lerp(a,lu,.4)*1.5+.01,m)*lerp(.6,1.3,d.g);float3 F=F0+(1-F0)*pow(1-nv,4)*.75*(1-.7*ro);
 float3 h=normalize(L+V),h2=normalize(L2+V);float sp=min(ggx(saturate(dot(n,h)),max(al,.13)),9)*saturate(dot(n,L)*1.4+.1)+.35*min(ggx(saturate(dot(n,h2)),max(al,.12)),6)*saturate(dot(n,L2));
 float ciel=smoothstep(-.35,.95,dot(reflect(-V,n),up));
 float3 c=a*o.r*(.85*(.35+.65*(.5+.5*dot(n,up)))+.55*saturate(dot(n,L)))+F*o.r*(sp*.95+ciel*.6);
 float u=nv*1.5+0;float3 g=lin(iridescenceGradient.Sample(materialSampler,float2(saturate(u),.5)).rgb);
 c+=g*pow(saturate(d.r),1.5)*0.2*.06*(1-.75*smoothstep(.25,.7,nv))*(.55+.45*saturate(dot(n,L)))*o.r;c*=1.4;float hl=max(c.r,max(c.g,c.b));return hl>.45?c*(.45+.4*(1-exp(-(hl-.45)/.4)))/hl:c;}
// Pointes de la vague : longues dents etirees le long de l'arme.
float dent(float3 p){float w=p.z*.42+p.y*.33;float n=vn(float3(w*.7,p.x*.05,3))*1.4;return 7*pow(1-abs(2*frac(w*.55+n)-1),2.4)+4*pow(1-abs(2*frac(w*1.23+n*1.7+.3)-1),4);}
float3 vague(float3 c,float3 p,float f,float dir,float fin,float lg){float b=dir*(f-p.x)+dent(p)-4;float k=smoothstep(-.1,.5,b)*(1-smoothstep(lg*.45,lg,b))*fin;
 c=lerp(c,lin(cN)+c*.06,k);float w=.22+.55*vn(p*.5+7);float e=exp(-pow((b-.2)/w,2));float q=.26*exp(-pow((b-1.3)/1.5,2))*vn(p*.9+2);return lerp(c,rampe(saturate(e*1.1+q)),saturate(e*1.5+q)*fin);}
float4 skinShade(Pixel i,float4 base){
 int l=int(skinState.x+.5);float3 V=-normalize(i.p),p=i.localPos,c;float te=skinTimes.x,ti=skinState.y,tr=skinTimes.y,tf=tir();
 float A=saturate(1.0*pic2(ti,.0,.25,1.6,2.1)+.9*pic2(tf,-.02,0,.08,.3)+.6*pic2(te,.4,.6,.9,1.1));
 if(l==2)c=rampe(saturate(.42+.5*A))*(.5+1.0*A);
 else{c=metal(i,V,0);
  // lumiere des fentes sur les parois
  float fe=smoothstep(13.5,15.5,p.x)*(1-smoothstep(23.5,25.5,p.x))*smoothstep(6.6,8.2,p.z)*(1-smoothstep(9.9,10.6,p.z))*(1-smoothstep(2.4,3.4,abs(p.y)));c*=1-.45*fe;c+=lin(cM)*fe*(.004+.09*A);
  if(p.z>10.2){float2 q=float2(p.x*.16+viewTime.x*.22,abs(p.y)*.75);float e=pow(1-abs(2*vn(float3(q,1+viewTime.x*.12))-1),3)*.8+pow(1-abs(2*vn(float3(q*2.1+4,viewTime.x*.2))-1),5)*.6;float z=smoothstep(3.4,.4,abs(p.y))*smoothstep(1,7,p.x)*(1-smoothstep(33,36,p.x));c*=1-.85*saturate(e*1.2-.12)*z;}
  // losange (SM_VoidBorn_Revolver_Diamond)
  float ay=abs(p.y);float d=max(dot(float2(13.06-p.x,ay),float2(.426,.905)),dot(float2(p.x-22.25,ay),float2(.121,.993)));
  if(p.z>10.4&&i.n.y*skyUp.y+dot(i.n,skyUp.xyz)>-9){float t=smoothstep(.02,-.05,d);float li=t*smoothstep(-.26,-.12,d);c=lerp(c,lin(cS)*.5,t);c=lerp(c,rampe(.62+.25*A),li);}}
 // inspection : une vague vers la crosse, puis une vers la bouche
 if(ti>.2&&ti<1.25)c=vague(c,p,-12+48*exp(-(ti-.2)*2.6),-1,1-smoothstep(1.05,1.25,ti),16);
 if(ti>1.0&&ti<2.0)c=vague(c,p,-12+(ti-1)*62,1,1-smoothstep(1.8,2.,ti),22);
 // sortie : arme sombre, l'or monte de la crosse, puis tout se referme sur le dessus
 if(te>=0&&te<.66){float D=length((p-float3(17,0,11))*float3(1,1.2,1.1));float a=atan2(p.y+(p.z-11)*.5,p.x-17);float st=vn(float3(a*3.2,D*.05,te*3));float pt=pow(1-abs(2*frac(a*1.27+st*.5)-1),2.5);
  float W=lerp(36,2,smoothstep(.20,.47,te));float o=smoothstep(W-3,W+10,D+3*st);float noir=smoothstep(.45,.75,vn(float3(a*4.5,D*.09-te*2,1)))*smoothstep(.36,.44,te);
  float3 g=lerp(lin(cS)*(.25+.9*vn(p*.35)),rampe(.44+.12*st+.35*exp(-pow((D-W-4)/5,2))),o);g=lerp(g,lin(cS)*.12,noir*.92);
  float R=lerp(44,-3,smoothstep(.38,.61,te))+pt*7*smoothstep(.36,.45,te);float x=R-D;float dans=smoothstep(-.15,.15,x);float bo=exp(-pow(x/.8,2))*step(.38,te);
  c=lerp(c,g,dans);c=lerp(c,rampe(1),saturate(bo));}
 // retour du portail : l'arme se recompose de la crosse vers la bouche
 if(tr>1.9&&tr<2.14)c=vague(c,p,-8+(tr-1.93)*250,1,1-smoothstep(2.08,2.14,tr),1);
 if(tr>1.9&&tr<2.14){float f=-8+(tr-1.93)*250;c=lerp(c,lin(cS)*.15,smoothstep(1,5,p.x-f-dent(p)+4));}
 // dans le portail : silhouette sombre
 if(tr>1.05&&tr<1.98)c=lerp(c,c*.18+lin(cM)*.02,smoothstep(1.08,1.22,tr)*(1-smoothstep(1.90,1.96,tr)));
 // tir : couronne en feu sur la bouche
 if(tf>=0&&tf<.24){float n=dent(p*float3(1,1.6,1.6));float x=p.x-(33.6-n*.55*(1-smoothstep(.05,.22,tf)));float k=smoothstep(-.2,.3,x)*(1-smoothstep(.12,.23,tf));c=lerp(c,rampe(.5+.4*smoothstep(1.4,0,abs(x-.3))),k);}
 return float4(srgb(saturate(c)),1);}
