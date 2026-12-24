// Local design coordinates follow the supplied gallery view. The weapon is
// rolled in the hand, so increasing x points towards the cutting edge.
float odBand(float d,float softness){return exp(-abs(d)*softness);}
float odSpark(float x){return frac(sin(x)*4397.143);}
float4 skinShade(Pixel i, float4 base){
    int id=int(skinState.x+.5);
    float3 glow=float3(0.82745,0.30588,1.00000), hot=float3(1.00000,0.87843,1.00000);
    float3 n=normalize(i.n), viewDir=normalize(-i.p), refl=reflect(-viewDir,n);
    float3 pos=i.localPos;
    float x=pos.x, y=abs(pos.y),z=pos.z;
    float3 paint=pow(max(.00001,tint.rgb),.4545);
    float t=viewTime.x, age=skinState.y;
    float rev=age<0.?0.:max(.68*saturate(1.-age*1.1),
        smoothstep(2.07,2.4,age)*(1.-smoothstep(3.35,3.98,age)));
    float draw=skinEvent.w>0.?smoothstep(.06,.23,skinEvent.z)*(1.-smoothstep(.72,1.22,skinEvent.z)):0.;
    float throttle=max(rev,max(draw,skinAction.w));
    float load=saturate(.06+.027*sin(6.5*t)+1.23*throttle);
    float3 gold=lerp(glow,hot,.36);
    float shine=pow(saturate(1.-abs(refl.y-.52*refl.x+.18)),9.);
    float strip=pow(saturate(1.-abs(refl.x+.56*refl.z-.15)),33.);
    float rim=pow(1.-saturate(abs(dot(n,viewDir))),3.);
    float axial=dot(refl,float3(.41,.78,.28));
    float big=.5+.5*cos(.107*z+1.06*x+3.1*axial);
    float bevel=1.-abs(normalize(i.localNrm).y);
    float brush=(odSpark(floor(x*180.)*13.53+floor(z*1.8))-.5)*.021;
    float glint=odBand(x-.71+.018*z-.68*refl.x,2.88);
    float3 cool=float3(.83,.94,1.);
    float3 room=cool*(.061+.16*big*big+.36*shine+.28*strip+.09*rim);
    float sweep=pow(saturate(1.-abs(frac(z*.0125-t*.91)-.5)*5.),3.);
    float gap=x-(3.62-.037*(z-21.5));
    float3 light=glow*(.17+.28*load+.18*sweep)*odBand(gap,.98)*smoothstep(20.,32.,z);
    float3 col=paint*.61+base.rgb*.31+room*.44+brush;
    if(id==10){
        float seg=clamp(round((32.02-z)/.479),0.,9.);
        float3 lamp=seg>=9.?float3(1.,.092,.02):lerp(glow,hot,.54);
        float active=smoothstep(seg+.2,seg+.66,load*10.);
        return float4(lerp(float3(.092,.114,.135),lamp+.22*hot,active)+.065*shine,1.);
    }
    if(id==7 || id==8){
        if(id==7) return float4(lerp(float3(.085,.116,.16)+room*.46,hot+.21*glow,load),1.);
        return float4(lerp(glow,hot,saturate(.44+.51*load+.31*sweep)),1.);
    }
    if(id==12)return float4(.015+.14*room,1.);
    if(id==13){
        // Concave main flat, satin finish, shadow under the sliding carriage.
        float gradient=saturate(.51+.195*x+.16*sin(.104*z+axial));
        float spec=pow(.5+.5*cos(.135*z-.66*x+3.61*axial),6.);
        col=paint*(.48+.38*gradient)+cool*(.13*spec+.083*shine+.08*glint)+.14*base.rgb+brush;
        col*=.67+.33*smoothstep(42.,49.,z);
        col+=light*.55+.08*glow*load*gradient;
    }else if(id==14){
        float white=smoothstep(.04,.88,bevel);
        col=lerp(paint*.49,glow,.48+.19*load)+hot*(.04+.04*load+.19*sweep+.1*white);
        col+=.11*room+brush;
    }else if(id==15){
        col=paint*(.4+.22*big)+cool*(.05+.28*shine+.16*big*big)+hot*(.06+.26*load)*(.56+.44*sweep);
        col+=.18*glow*load;
    }else if(id==16){
        col=paint*(.52+.34*big)+room*.52+glint*.11+gold*load*(.17+.31*glint);
        col+=.17*bevel;
    }else if(id>=17){
        col=paint*(.79+.15*big)+.16*room+brush;
    }else if(id==1 || id==6){
        float knurl=(z<1.?sin(51.*x+7.*z)*sin(51.*x-7.*z):0.);
        col=paint*(.61+.24*big)+.31*base.rgb+.31*room+.15*bevel+brush+.012*knurl;
        col+=light*.33;
    }else if(id==3 || id==4){
        float lineLight=odBand(x+.086*z-3.64-.19*refl.x,3.);
        col=paint*(.64+.24*big)+.23*base.rgb+room*.31+.07*pow(big,7.);
        col+=bevel*.18+.21*lineLight+.086*glint+brush;
        col+=glow*load*.08;
    }else if(id==5){
        float2 delta=float2(x-.268,z-10.335);
        float spec=pow(saturate(1.-abs(sin(atan2(delta.y,delta.x)*2.+refl.x))),3.);
        col=paint*(.65+.21*big)+room*.48+.16*bevel+brush;
        col+=length(delta)<1.42 ? .24*spec : .15*pow(big,6.);
    }else if(id==2 || id==9){
        col=paint*(.41+.22*big)+.81*room+.21*bevel+brush+.3*light;
    }else if(id==11)col=lerp(float3(.32,.021,.012),gold,.73*load);
    return float4(max(0.,col),1.);
}
