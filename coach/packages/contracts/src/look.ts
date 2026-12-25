import { z } from "zod";

/** How the player's own game looks: read from openVaim's settings, used to draw clips the way they play. */
const Opacity = z.number().min(0).max(1);
const Px = z.number().min(0).max(100);

export const Crosshair = z.object({
  color: z.string().regex(/^#[0-9a-f]{6}$/i),
  outline: z.object({ opacity: Opacity, thickness: Px }).nullable(),
  dot: z.object({ opacity: Opacity, thickness: Px }).nullable(),
  /** Inner, then outer lines, at rest (no movement or firing spread). Pixels of `view.height`. */
  lines: z.array(z.object({ opacity: Opacity, thickness: Px, length: Px, vertical: Px, offset: Px })).max(2),
});
export type Crosshair = z.infer<typeof Crosshair>;

export const GameLook = z.object({
  crosshair: Crosshair.nullable(),
  view: z.object({
    /** Aspect of the camera; the picture fills `w` × `h` (shares of the screen, centred). */
    cameraAspect: z.number().min(1).max(3),
    w: z.number().gt(0).max(1),
    h: z.number().gt(0).max(1),
    /** Horizontal stretch of crosshair and HUD (4:3 stretched = 1.33). */
    hudStretch: z.number().min(0.5).max(2),
    /** Vertical resolution the crosshair pixels refer to. */
    height: z.number().int().min(240).max(8640),
  }),
  viewModel: z.object({ fov: z.number().min(40).max(130), hand: z.enum(["right", "left"]) }),
});
export type GameLook = z.infer<typeof GameLook>;

export const DEFAULT_LOOK: GameLook = {
  crosshair: null,
  view: { cameraAspect: 16 / 9, w: 1, h: 1, hudStretch: 1, height: 1080 },
  viewModel: { fov: 70, hand: "right" },
};
