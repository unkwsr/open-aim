// Playlists and the "in-game gap" warmup.
//
// Warmup = calibration flicks → pre-aim on today's maps → long quiet holds with random-timed
// swings → anti-flash. Calibration always comes first (it is the warm-up); the other blocks are
// ordered by how much your current weaknesses need them.
import {
  AiPlaylist,
  TEMPLATE_FOR_METRIC,
  type AiDrill,
  type DrillRef,
  type DrillTemplate,
  type PlaylistStep,
  type WarmupFocus,
  type WeaknessReport,
} from "@vaim-coach/contracts";
import { playlistIdFor } from "./ids.js";
import { mapIdOf } from "./maps.js";
import { aiName, MAX_PLAYLIST_NAME } from "./naming.js";
import { chooseDrill, codeOf, paramsFor, pickWarmup, templateWeights, type DrillChoice } from "./plan.js";

/** Build a playlist Coach can write: `AI · ` name, stable id from the name, validated. */
export function makePlaylist(name: string, steps: PlaylistStep[], now: Date): AiPlaylist {
  const full = aiName(name, MAX_PLAYLIST_NAME);
  return AiPlaylist.parse({ id: playlistIdFor(full), name: full, items: steps, opts: {}, made: now.getTime() });
}

export interface WarmupInput {
  /** Lobby drills (adapter list_drills). */
  catalog: readonly DrillRef[];
  now: Date;
  /** Latest WeaknessReport, if any. Without one the warmup uses the canonical order. */
  report?: WeaknessReport | null;
  /** Maps you expect to play today, any spelling. Defaults to the report's map. */
  maps?: readonly string[];
  /** MCP create_warmup(focus): a metric to put right after calibration, or "auto". */
  focus?: WarmupFocus;
}

export interface WarmupBlock {
  template: DrillTemplate;
  weight: number;
  choices: DrillChoice[];
  rounds: number;
}

export interface Warmup {
  playlist: AiPlaylist;
  /** Generated drills the playlist uses. Write (validated) before the playlist. */
  drills: AiDrill[];
  blocks: WarmupBlock[];
}

export const WARMUP_NAME = "Warmup";
const CANONICAL: DrillTemplate[] = ["pre_aim_map", "hold_swing", "anti_flash"];
const MAX_MAPS = 3;

export function buildWarmup(input: WarmupInput): Warmup {
  const weights = input.report ? templateWeights(input.report) : {};
  const focusT = input.focus && input.focus !== "auto" ? TEMPLATE_FOR_METRIC[input.focus] : null;

  // Blocks after calibration: the canonical three, plus the focus template if it is another one.
  const rest = [...CANONICAL];
  if (focusT && !rest.includes(focusT)) rest.push(focusT);
  const w = (t: DrillTemplate) => weights[t] ?? 0;
  rest.sort((a, b) => {
    if (a === focusT) return -1;
    if (b === focusT) return 1;
    return w(b) - w(a) || CANONICAL.indexOf(a) - CANONICAL.indexOf(b);
  });

  const mapIds = [...new Set((input.maps?.length ? input.maps : [input.report?.match.map ?? null]).map(mapIdOf).filter((m): m is string => !!m))].slice(0, MAX_MAPS);
  const roundsFor = (t: DrillTemplate) => (t === focusT || w(t) >= 2 ? 2 : 1);

  const blocks: WarmupBlock[] = [];
  const ctx = { catalog: input.catalog, now: input.now };
  // Plain blocks use openVaim's own drills when it has a fitting one; weaknesses keep their made-to-measure drill.
  const plain = (t: DrillTemplate, params: Parameters<typeof chooseDrill>[1], why: string): DrillChoice => {
    const ref = t !== focusT && w(t) === 0 ? pickWarmup(input.catalog, t, mapIds[0] ?? null) : null;
    return ref ? { kind: "existing", template: t, ref, why } : chooseDrill(t, params, ctx, why);
  };
  blocks.push({
    template: "calibration_flicks",
    weight: 0,
    rounds: 1,
    choices: [plain("calibration_flicks", {}, "Warm-up")],
  });
  for (const t of rest) {
    const params = paramsFor(t, w(t), input.report);
    const why = t === focusT ? "Your focus" : w(t) > 0 ? `Weakness (z ${w(t).toFixed(1)})` : "In-game gap";
    let choices: DrillChoice[];
    if (t === "pre_aim_map" || t === "anti_flash") {
      // One per map you play today; maps without a lobby drill share one generated arena drill.
      const perMap = mapIds.map((m) => chooseDrill(t, params, { ...ctx, map: m }, why));
      const existing = perMap.filter((c) => c.kind === "existing");
      choices = existing.length ? existing : [chooseDrill(t, params, ctx, why)];
      if (t === "anti_flash") choices = choices.slice(0, 1);
    } else {
      choices = [plain(t, params, why)];
    }
    blocks.push({ template: t, weight: w(t), rounds: roundsFor(t), choices });
  }

  const steps: PlaylistStep[] = [];
  const drills = new Map<string, AiDrill>();
  for (const b of blocks) {
    for (const c of b.choices) {
      const code = codeOf(c);
      if (steps.some((s) => s.code === code)) continue;
      steps.push({ code, rounds: b.rounds });
      if (c.kind === "generated") drills.set(code, c.drill);
    }
  }
  return { playlist: makePlaylist(WARMUP_NAME, steps, input.now), drills: [...drills.values()], blocks };
}
