#pragma once

// screen-fx-v1 (brief 7): the 2D screen-space ability effects of the web round.
// Ported from original/app/site/local/dash-screen-rays.mjs, reyna-display.mjs (screen tint) and
// iso-display.mjs (shield edge). Drawn with ImGui draw lists over the 3D frame and under the HUD.

struct ImDrawList;

namespace aimval {

// Raw values for the screen pass. frame_loop.cpp fills it from `AbilityView`/`AbilityState`
// (brief 7: only the block that fills `frame.ingame_hud` was touched).
struct AbilityScreenFxInput {
    bool enabled{};
    float time{}; // Round seconds (pulse clock). Web uses the render clock; both are wall time.

    // Jett Tailwind (spec 1.2).
    int jett_phase{};              // 0 ready, 1 priming, 2 primed, 3 dashing
    float jett_phase_seconds{};    // Seconds since the current phase started
    float jett_dir_x{}, jett_dir_z{}; // Dash direction in world XZ
    float jett_yaw{};              // Camera yaw, to make the dash a screen-space cardinal

    // Reyna Dismiss / Devour (spec 2.3): 0..1 weights, already faded like the web.
    float reyna_dismiss{};
    float reyna_devour{};

    // Iso shield edge (spec 3.3): 0..1 weights.
    float iso_shield{};
    float iso_form{};  // 1 right after the cast, falls to 0 over .45 s
    float iso_break{}; // 1 right at the break, falls to 0 over .35 s
};

void draw_ability_screen_fx(ImDrawList* dl, float width, float height,
                            const AbilityScreenFxInput& in);

} // namespace aimval
