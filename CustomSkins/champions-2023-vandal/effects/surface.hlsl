// Champions 2023. Surface-specific output is display RGB like the main model target.
// All distances are in local model cm so the light grid stays attached during reload.
float c23rim(Pixel i) {
    float edge = 1-saturate(abs(dot(normalize(i.n),normalize(i.p))));
    return edge*edge*edge;
}

float3 c23Alloy(Pixel i, float3 lit) {
    float3 p = i.localPos;
    float rim = c23rim(i);
    float gold = smoothstep(.055,.23,lit.r-lit.b);
    float shine = saturate(dot(normalize(i.n),normalize(float3(-.35,.65,.6))));
    float band = pow(saturate(1-abs(shine-.72)*3.5),4);
    float3 finish = lerp(float3(.025,.016,.040),float3(.183,.097,.005),gold);
    float3 metal = lit*lerp(.82,.72,gold) + finish*(.49+.55*shine) +
        (rim*.30+band*.17)*lerp(float3(.53,.53,.74),float3(1,.92,.59),gold);
    float rear = 1-smoothstep(-4,2,p.x);
    metal += rear*float3(.065,.074,.15)*(.26+.74*shine);
    metal += skinAction.w * smoothstep(27,82,p.x) * float3(.42,.19,.024);
    float plate = step(.35,p.z)*step(p.z,14.14)*step(-1.25,p.x)*step(p.x,27.1);
    float3 dark = lit*float3(.35,.33,.265)+float3(.033,.021,.057)+.07*rim;
    metal = lerp(metal, dark,plate);
    if (p.x > 55. && p.z < 11.2) metal *= .48;
    float glint = pow(saturate(1.-abs(shine-.66)*6.),4.);
    metal += gold*glint*float3(.36,.36,.28);
    return metal;
}

// Isolate one inward arrow from the supplied sheet. Mirroring this sector
// keeps the four Champions arrows together and excludes the separate V logos.
float c23StockEmblem(float2 xy) {
    float2 q = abs(xy);
    float2 sector = float2(max(q.x,q.y), min(q.x,q.y));
    float2 uv = (float2(477.5,353.) + float2(-245.,245.)*saturate(sector))/1024.;
    float ink = iridescenceMask.SampleLevel(clampedSampler,uv,1.).b;
    return ink*(1.-smoothstep(.55,.58,sector.y))*(1.-smoothstep(.97,1.0,sector.x));
}

float4 c23Surface(Pixel i) {
    float layer = skinState.x;
    float3 p = i.localPos;
    float t = viewTime.x;
    float inspect = smoothstep(0.,.6,skinState.y);
    float beat = skinState.w;
    float burst = skinAction.y;
    float2 delta = p.xz-float2(8.23,11.43);
    float d = length(delta);
    float rim = c23rim(i);
    if (layer == 12) {
        float r = length(p.xz);
        float halo = i.uv.x; // Profile from the bevelled Blender mesh.
        float rays = exp2(-abs(p.z)*7.)*exp2(-r*.74);
        float luminance = lerp(.42+.04*sin(t*7.),.32+.31*beat,inspect)+.14*burst;
        float2 dir = p.xz/max(.001,r);
        float glint = .55+.45*dot(float2(dir.x*dir.x-dir.y*dir.y,2.*dir.x*dir.y),
                                  float2(cos(t*1.42),sin(t*1.42)));
        float3 border = float3(1.,.79,.37)*i.uv.y*(.36+.56*glint)*lerp(.20,1.,inspect);
        return float4(float3(1.,.48,.022)*luminance*(halo+rays*.39) + border,1.);
    }
    if (layer == 13) {
        float3 base = colorMap.Sample(materialSampler,i.uv).rgb;
        float purple = step(.15,base.b-base.g);
        // Preserve the unlit housing around the separate tritium mesh.
        float3 housing = srgb(base)*.68 + .13*rim;
        return float4(lerp(housing,float3(.10,.035,.015),purple),1.);
    }
    if (layer == 2) {
        // Sloping rear display between the two gold edges. Use the full
        // emblem at every stage. Only its brightness changes with progression.
        float2 face = float2(p.y,(p.x-3.18)*1.24);
        if (abs(face.x) < .72 && abs(face.y) < .739 && abs(p.z-(.741*p.x+11.678)) < .043) {
            float2 q = face/.455;
            float mark = c23StockEmblem(q);
            float intensity = .82+.024*skinState.z+.06*beat;
            float3 gold = float3(1.,.716,.143)*mark*intensity;
            float3 glow = float3(.246,.109,.019)*exp2(-dot(q,q)*1.74);
            return float4(float3(.031,.016,.052)+gold+glow,1.);
        }
        // Smoked violet crystal. Keep the light guides visible behind the coat.
        float3 R = reflect(normalize(i.p),normalize(i.n));
        float stripe = pow(saturate(1.-abs(R.y+.24*R.x+.12)*3.2),6.);
        float3 coat = float3(.066,.038,.168)+float3(.27,.25,.45)*stripe + .31*rim;
        float glow = exp(-.48*d);
        coat += float3(1.,.55,.08)*glow;
        return float4(coat,(.305+.095*stripe+.09*rim)*smoothstep(.91,2.2,d));
    }
    if (layer == 3) {
        float id = round(i.t.w);
        float hot = step(.5,id)*step(id,skinState.z);
        float wave = .5+.5*cos(d*1.1-t*2.2+id*.54);
        float3 hue = lerp(float3(.31,.035,1),float3(.77,.09,1),smoothstep(1.,4.,id));
        hue = lerp(hue,float3(1,.36,.73),smoothstep(4.,6.,id));
        hue = lerp(hue,float3(1,.71,.15),smoothstep(5.6,8.,id));
        float facet = abs(dot(normalize(i.n),normalize(float3(.5,.86,.27))));
        float3 ink = lerp(float3(.048,.028,.093),float3(.39,.25,.112),
                         (.04+.7*facet*facet)*(.37+.63*wave));
        float light = .87+.50*wave+.24*facet+.17*beat+.36*burst;
        return float4(lerp(ink,hue*light,hot)+rim*.14,1.);
    }
    if (layer == 4) {
        float variation = .70+.13*sin(p.x*.5-t*2.)+.17*beat+.15*burst;
        return float4(float3(1.30,.92,.29)*variation+rim*.23,1);
    }
    if (layer == 5 || layer == 6) {
        return float4(float3(1,.90,.56), layer==5 ? .79 : .085);
    }
    if (layer == 7) {
        // Gold front, two orange echoes. Chevrons separate with the inspect envelope.
        float front = saturate(.5+p.y*1.85);
        float edge = smoothstep(.45,1.25,length(p.xz));
        float shine = lerp(.5+.5*sin(p.x*2.6+p.z*4.+t*6.),.28+.64*beat,inspect);
        float3 gold = lerp(float3(.86,.17,.002),float3(1.04,.77,.019),front);
        gold += float3(.1,.17,.22)*(shine*.58 + edge*.32 + beat*.3 + burst);
        gold += inspect*float3(.10,.12,.025)*beat;
        return float4(gold,1);
    }
    if (layer == 8 || layer == 9) {
        // The white-gold contact line fades into violet above the silhouette.
        // Advect the narrow crests with the surface, without scrolling the base.
        float h = saturate(1.-i.uv.y);
        float phase = p.x + .14*sin(p.x*1.8 + t*3.2) + h*h*.28*sin(p.x*3.2-t*3.7);
        float a = .5+.5*cos(phase*2.08-t*2.9+sin(.83*p.x+t*2.05));
        float crest = pow(saturate(a),12.);
        float spark = .5+.5*sin(p.x*1.25+t*4.6);
        float height = .25+.065*spark+crest*(.21+.28*spark)+.06*beat;
        float field = exp2(-6.2*h*h) * (1.-smoothstep(.64,.97,h));
        float core = 1.-smoothstep(.02,height,h);
        float wedge = 1.-smoothstep(.03,.32,abs(h-.09));
        float energy = 1.+.18*burst+.075*beat;
        float3 fringe = float3(.222,.155,.383)*field*(.87+.13*spark);
        float3 white = float3(1.,.863,.637)*(.70*core+.12*wedge);
        float3 violet = float3(.112,.071,.185)*exp2(-6.*abs(h-height*.67));
        float fade = 1.-smoothstep(.69,.98,h);
        if (p.x < 0.) {
            fade *= 1.-smoothstep(-2.46,-1.38,p.x);
            if (layer==8) fade *= smoothstep(-8.32,-7.20,p.x);
        } else {
            fade *= smoothstep(layer==8 ? 2.54 : 1.21,layer==8 ? 3.24 : 2.10,p.x);
        }
        float front = smoothstep(38.,56.,p.x);
        float gain = lerp(.94,.65,front)*lerp(1.,.88,inspect);
        return float4((fringe+white+violet)*energy*fade*gain,1.);
    }
    if (layer == 11) {
        return float4(.041,.019,.066,1);
    }
    // LED panel. In the reference violet crosses the stock at +2.7 s,
    // then gold crosses the forward facets at +3.8 s. Use the blue mask.
    // The clock can be hours into a session when inspect begins. Crossfade
    // the incoming light from black instead of interpolating their timestamps.
    float clock = skinState.y >= 0. ? skinState.y : t+2.00;
    float center = frac((clock-1.93)/3.25)*122.-44.;
    float dx = p.x-center;
    float wave = exp2(-dx*dx*.0076);
    if (skinState.y >= 0.) wave *= smoothstep(.0,.25,skinState.y);
    float2 grid = float2(p.x+.28*p.z, p.z-abs(p.y)*.52)*4.74;
    // Unfold the two rear LED faces onto one grid so the existing violet
    // sweep lights a single Champions motif across the seam.
    bool onStock = p.x < -.35 && p.z > 7.;
    const float2 density = float2(4.9,7.4);
    if (onStock) {
        float across = p.y + sign(p.y)*max(0.,11.78-p.z)*.80;
        grid = float2(-p.x,across)*density;
    }
    float2 cell = floor(grid);
    float2 tex = cell*float2(.0082,-.0082) + float2(.095-.15*clock,.54);
    float mask = iridescenceMask.SampleGrad(materialSampler,tex,ddx(grid)*.0077,ddy(grid)*.0077).b;
    if (onStock) {
        float2 ledPos = (cell+.5)/density;
        mask = c23StockEmblem(float2(ledPos.y,3.74-ledPos.x)/float2(1.64,2.20));
    }
    float aa = clamp(length(fwidth(grid))*.21,.035,.37);
    float dist = length(frac(grid)-.5);
    float led = 1.-smoothstep(.218-aa,.218+aa,dist);
    float light = (1.0+.31*(1.-smoothstep(0.,12.,p.x)))*wave*(.17+.94*led)*(.075+.925*mask)*(.95+.25*beat);
    float3 hue = lerp(float3(.59,.48,1.),float3(1.,.69,.115),smoothstep(4.,19.,p.x));
    float3 rgb = hue*light;
    // Lower frequency reflection across the glass below the gold trim.
    float sheen = exp2(-.16*pow(abs(p.x+1.95*p.z-24.-4.*sin(t*.7)),2.));
    rgb += float3(.065,.056,.135)*sheen*smoothstep(2.,7.,d);
    // A faint, broken violet field persists on the stock between sweeps.
    float scintillation = .5+.5*cos(dot(cell,float2(19.71,21.97)) + t*4.);
    rgb += float3(.21,.18,.40)*mask*led*scintillation*(1.-smoothstep(-5.,1.,p.x));
    float halo = exp2(-d*d*.28);
    rgb += float3(1.,.41,.048)*halo*(.35+.11*sin(t*7.)+.25*beat);
    // A new elimination restarts the band on the attached panel mesh.
    // The emblem, outlines and inspect pulse run on separate layers.
    float age = skinAction.z;
    bool fifth = skinAction.x > .5;
    if (age >= 0. && age < (fifth ? 2.45 : .30)) {
        float x = p.x + .54*(p.z-10.);
        float deltaX = x-(12.+206.*age);
        float band = exp2(-.017*deltaX*deltaX);
        float mist = exp2(-.0055*deltaX*deltaX);
        float tail = 0.;
        if (fifth) {
            // The pale lavender front leaves violet in the glass and returns
            // toward the rear about a second later.
            float back = x-(62.-65.*(age-1.25));
            float echo = smoothstep(1.04,1.32,age)*(1.-smoothstep(1.92,2.45,age));
            band += .72*echo*exp2(-.004*back*back);
            mist += .80*echo*exp2(-.0018*back*back);
            tail = smoothstep(-12.,9.,-deltaX)*(1.-smoothstep(1.15,2.45,age));
        }
        // Scatter the LEDs into the glass near the moving highlight.
        float glow = band*band;
        float hot = (.38+.62*mask)*(.19+1.16*led);
        float scatter = glow*(.65+.35*cos(p.z*1.75+p.x*.24));
        float3 tint = fifth ? float3(.55,.25,1.) : float3(1.,.62,.032);
        float3 peak = fifth ? float3(1.,.86,.73) : float3(1.,.83,.19);
        float3 flash = tint*(mist*(.22+.12*mask)+(.085+.084*led)*tail)
                     + peak*(hot*band+.52*scatter);
        flash *= 1.-.47*smoothstep(37.,56.,x);
        // Short reflected light on the rear dots at the start of the pass.
        if (p.x < 0.) {
            float rear = saturate(1.-age/.156);
            flash += (fifth ? float3(1.,.80,.61) : float3(.51,.29,.89))
                   * rear*(.13+mask*(.34+led*1.45));
        }
        float envelope = 1.-smoothstep(.225,.30,age);
        if (fifth) envelope = 1.-smoothstep(2.12,2.45,age);
        rgb = rgb*(1.-envelope*(fifth ? .78 : .65)) + flash*envelope;
    }
    return float4(rgb,1.);
}

#define SKIN_OVERRIDE
bool skinOverride(Pixel i, out float4 result) {
    result = 0;
    if (skinState.x <= 1.5) return false;
    result = c23Surface(i);
    return true;
}
float4 skinShade(Pixel i, float4 base) { return float4(c23Alloy(i,base.rgb),1); }
