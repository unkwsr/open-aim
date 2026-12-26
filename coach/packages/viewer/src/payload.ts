import { ClipStatus, ClipTrack, Id, MinimapTransform, WriteAck, z } from "@vaim-coach/contracts";

/**
 * What Coach hands the viewer window, and the window's host API. Built only
 * from contract types; parsed on both sides of the window boundary.
 */
export const ViewerPayload = z.object({
  clips: z.array(ClipTrack).min(1),
  /** Minimaps by `mapId` (= RoundTrack.map). imageUrl is a data: URL; the window never touches the network. */
  minimaps: z.array(MinimapTransform),
  startClipId: Id.nullable(),
  review: z.record(Id, z.object({ status: ClipStatus, note: z.string().nullable() })),
  speeds: z.array(z.number().positive()).min(1),
  coneHalfAngleDeg: z.number().positive().max(90),
});
export type ViewerPayload = z.infer<typeof ViewerPayload>;

export const MarkReviewedRequest = z.object({ clipId: Id, note: z.string().max(2000) });
export type MarkReviewedRequest = z.infer<typeof MarkReviewedRequest>;
export { WriteAck as MarkReviewedReply };

/** Exposed by the window's preload as `window.coachViewer`. Results are untrusted until parsed. */
export interface ViewerHost {
  load(): Promise<unknown>;
  markReviewed(req: MarkReviewedRequest): Promise<unknown>;
}
