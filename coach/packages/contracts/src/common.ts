import { z } from "zod";

/** Epoch milliseconds. */
export const EpochMs = z.number().int().nonnegative();
export type EpochMs = z.infer<typeof EpochMs>;

/** Non-empty string id. */
export const Id = z.string().min(1).max(128);
export type Id = z.infer<typeof Id>;

/** VALORANT match id (from the replay header). */
export const MatchId = Id;
export type MatchId = z.infer<typeof MatchId>;

/** Riot ID, e.g. "Name#TAG". */
export const RiotId = z.string().regex(/^.{3,16}#[A-Za-z0-9]{2,5}$/, "Riot ID must look like Name#TAG");
export type RiotId = z.infer<typeof RiotId>;

/** 3D vector in VALORANT world units (cm). UE: left-handed, Z-up. */
export const Vec3 = z.tuple([z.number(), z.number(), z.number()]);
export type Vec3 = z.infer<typeof Vec3>;

/** Degrees. */
export const Deg = z.number().finite();

export const SHA256_HEX = /^[0-9a-f]{64}$/;
export const Sha256 = z.string().regex(SHA256_HEX, "sha256 must be 64 lowercase hex characters");

/** Result every openVaim hook probe returns (README.md rule 2). */
export const ProbeResult = z.object({
  ok: z.boolean(),
  detail: z.string().max(500),
});
export type ProbeResult = z.infer<typeof ProbeResult>;

/** Standard error envelope for the Local API and MCP. */
export const ErrorCode = z.enum([
  "bad_request",
  "unauthorized",
  "not_found",
  "conflict",
  "feature_unavailable",
  "coach_offline",
  "waiting_for_parser",
  "internal",
]);
export type ErrorCode = z.infer<typeof ErrorCode>;

export const ErrorBody = z.object({
  error: z.object({
    code: ErrorCode,
    message: z.string(),
  }),
});
export type ErrorBody = z.infer<typeof ErrorBody>;

/** Prefix for everything Coach writes into openVaim (README.md rule 7). */
export const AI_PREFIX = "AI · ";
export const AiName = z
  .string()
  .max(80)
  .refine((s) => s.startsWith(AI_PREFIX) && s.length > AI_PREFIX.length, {
    message: `name must start with "${AI_PREFIX}"`,
  });
