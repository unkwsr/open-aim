// Sculta slivers shed from the blade at staggered phases.
if (skinState.x>3.5 && v.uv.y>38. && v.uv.y<70.) {
 float seed=round(v.uv.y*.25)-10.;
 float life=frac(viewTime.x*(1.26+seed*.087)+seed*.437+seed*seed*.3127);
 pos.x-=life*(1.8+.32*seed);
 pos.z+=life*(2.4+.41*seed);
 pos.y+=sign(pos.y)*life*.65;
}

// Rotate the crest flare about its center with the view axes while leaving
// the crest itself skinned to its own magazine. Units are model centimeters.
if(skinState.x>3.5 && abs(v.uv.y-32.)<1.5){
 float3 localOffset=float3(v.uv.x*9.2,0.,(v.uv.y-32.)*1.35);
 float3 right=normalize(skin[0].xyz),up=normalize(skin[1].xyz);
 pos-=localOffset;
 pos+=right*(localOffset.x*.91)+up*localOffset.z;
}

if(skinState.x>3.5 && v.uv.y>76.){
 float2 q=v.uv-float2(0.,round(v.uv.y*.25)*4.);
 if(v.uv.y>82.)q=q*float2(1.32,.43)-float2(0.,1.13);
 float z=.032;
 float3 goal=float3(q*(.265*z/abs(projection[1][1]))*smoothstep(.48,.96,skinTimes.w),-z);
 // Legion ScopeTarget expressed in the root mesh bind frame.
 float3 anchor=mul(skin,float4(11.022,-.01,19.236,1.)).xyz;
 float depth=max(.15,-anchor.z);
 goal.xy=goal.xy*clamp(.25/depth,.85,1.15)+anchor.xy*(z/depth);
 float3 delta=goal-mul(skin,float4(0,0,0,1)).xyz;
 pos=mul(delta,(float3x3)skin)/max(1e-9,dot(skin[0].xyz,skin[0].xyz));
}
