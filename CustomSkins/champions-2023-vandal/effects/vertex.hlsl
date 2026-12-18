    // Stretch only the free side of the ridge. The opposite vertices stay
    // fixed on the stock and the rail when the equip or reload pose changes.
    if (skinState.x == 8 || skinState.x == 9) {
        float tip = saturate(1.-v.uv.y);
        float rear = 1.-smoothstep(-1.,1.,v.p.x);
        float flutter = .08*sin(pos.x*1.6-viewTime.x*4.) + .06*cos(pos.x*.9+viewTime.x*5.);
        pos.z += tip * (flutter + .22*rear);
    }
    // Face the three authored chevron depths towards the local viewer.
    if (skinState.x == 7 || skinState.x == 12) {
        float3 center = float3(8.23,0.,11.43);
        float3 eye = normalize(mul(-mul(skin,float4(center,1.)).xyz,(float3x3)skin));
        float side = sign(eye.y);
        float inspecting = smoothstep(0.0,.68,skinState.y);
        // Fade out the idle pulse. Each inspect starts on its own music clock.
        float pulse = (1.-inspecting)*pow(saturate(.5+.5*cos((viewTime.x-.15)*13.9626)), 7);
        float opening = skinState.w;
        float2 axis = abs(pos.x) > abs(pos.z)+.04 ? float2(sign(pos.x),0) : float2(0,sign(pos.z));
        float spread = .085*pulse + inspecting*lerp(-.016,.546,opening) + .29*skinAction.y;
        if (skinState.x == 7)
            pos.xz = pos.xz * (1.01+.045*pulse+inspecting*(.057*opening-.03)) + axis*spread*lerp(.88,1.,inspecting);
        float angle = .035*(opening-.5)*inspecting+.16*skinAction.y;
        float sn,cs;
        sincos(angle,sn,cs);
        pos.xz = float2(cs*pos.x-sn*pos.z, sn*pos.x+cs*pos.z);
        float turn = -.23*eye.x;
        sincos(turn,sn,cs);
        float depth = skinState.x == 12 ? .47 + pos.y : pos.y*lerp(1.35,.70,inspecting);
        pos.xy = float2(cs*pos.x-sn*depth,side*(.54+sn*pos.x+cs*depth));
        pos += center;
    }

