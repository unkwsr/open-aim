// Weakness → drill. Deterministic: same report + catalog + time → same choices (README.md rule 4).
import {
  TEMPLATE_FOR_METRIC,
  type AiDrill,
  type DrillRef,
  type DrillTemplate,
  type MetricName,
  type WeaknessReport,
} from "@vaim-coach/contracts";
import { mapIdOf } from "./maps.js";
import { generateDrill, severityFromZ, type TemplateParams } from "./templates.js";

export type DrillChoice =
  | { kind: "existing"; template: DrillTemplate; ref: DrillRef; why: string }
  | { kind: "generated"; template: DrillTemplate; drill: AiDrill; why: string };

/** Code to put in a playlist step for a choice. */
export const codeOf = (c: DrillChoice): string => (c.kind === "existing" ? c.ref.code : c.drill.item.shareCode);

const byName = (a: DrillRef, b: DrillRef) => (a.name < b.name ? -1 : a.name > b.name ? 1 : 0);
/** openVaim's own drills first, then the player's, then community ones. */
const RANK: Record<string, number> = { training: 0, target: 0, yours: 1, community: 2 };
const rank = (d: DrillRef) => RANK[d.source ?? "training"] ?? 3;
const bySource = (a: DrillRef, b: DrillRef) => rank(a) - rank(b) || byName(a, b);
/** Drills Coach may pick on its own: not its own, and nothing that still has to be downloaded. */
const notOurs = (catalog: readonly DrillRef[]) => catalog.filter((d) => !d.ai && d.installed !== false);

/**
 * A pre-aim drill on `mapId` from the lobby. Prefers "easy" for mild weaknesses and
 * "hard" for severe ones; otherwise the first by name.
 */
export function pickPreAim(catalog: readonly DrillRef[], mapId: string, severity: number): DrillRef | null {
  const hits = notOurs(catalog).filter((d) => d.mapId === mapId && (d.type === "aim" || /pre-?aim/i.test(d.name))).sort(bySource);
  const want = severity >= 0.5 ? /hard/i : /easy/i;
  return hits.find((d) => want.test(d.name)) ?? hits[0] ?? null;
}

/** An anti-flash drill on `mapId` (type flash, or "flash" in the name). */
export function pickAntiFlash(catalog: readonly DrillRef[], mapId: string): DrillRef | null {
  const hits = notOurs(catalog).filter((d) => d.mapId === mapId && (d.type === "flash" || /flash/i.test(d.name))).sort(bySource);
  return hits[0] ?? null;
}

const TARGET_FOR: Partial<Record<DrillTemplate, RegExp>> = { calibration_flicks: /flick|precision|click/i, tracking: /track/i };

/** For a plain warm-up block: a Target Workshop task, or for holds an angle-holding drill on `mapId`. */
export function pickWarmup(catalog: readonly DrillRef[], template: DrillTemplate, mapId: string | null): DrillRef | null {
  const want = TARGET_FOR[template];
  const hits = notOurs(catalog).filter((d) =>
    want ? d.source === "target" && want.test(`${d.skill ?? ""} ${d.name}`) : template === "hold_swing" && !!mapId && d.source === "training" && d.type === "hold" && d.mapId === mapId);
  return hits.sort(bySource)[0] ?? null;
}

export interface ChoiceContext {
  catalog: readonly DrillRef[];
  now: Date;
  /** Map of the match / today's map, any spelling (see mapIdOf). */
  map?: string | null;
}

/** Pick or build the drill for one template. Existing map drills win over generated ones. */
export function chooseDrill(template: DrillTemplate, params: TemplateParams, ctx: ChoiceContext, why: string): DrillChoice {
  const mapId = mapIdOf(params.map ?? ctx.map ?? null);
  const severity = params.severity ?? 0.5;
  if (mapId && template === "pre_aim_map") {
    const ref = pickPreAim(ctx.catalog, mapId, severity);
    if (ref) return { kind: "existing", template, ref, why };
  }
  if (mapId && template === "anti_flash") {
    const ref = pickAntiFlash(ctx.catalog, mapId);
    if (ref) return { kind: "existing", template, ref, why };
  }
  return { kind: "generated", template, drill: generateDrill(template, params, ctx.now), why };
}

// ---------------------------------------------------------------- weights from a report

export type TemplateWeights = Partial<Record<DrillTemplate, number>>;

/**
 * How much each template is needed, as a z-like number (≥ 0).
 * - Each top clip adds its z to the template of its dominant metric (max per template).
 * - Each non-provisional metric adds (|median| / |baseline| − 1) · 3, so a metric 33 % worse
 *   than your baseline counts like z = 1. Lower-is-better for every §7 metric.
 */
export function templateWeights(report: WeaknessReport): TemplateWeights {
  const w: TemplateWeights = {};
  const bump = (m: MetricName, v: number) => {
    const t = TEMPLATE_FOR_METRIC[m];
    if (Number.isFinite(v) && v > (w[t] ?? 0)) w[t] = Math.round(v * 100) / 100;
  };
  for (const c of report.clips) bump(c.dominant, Math.max(0, c.z));
  for (const m of report.metrics) {
    if (m.provisional || m.median === null || m.baseline === null || m.baseline === 0) continue;
    bump(m.metric, Math.max(0, (Math.abs(m.median) / Math.abs(m.baseline) - 1) * 3));
  }
  return w;
}

const WHY: Record<DrillTemplate, string> = {
  pre_aim_map: "Crosshair placement",
  micro_flick: "Flick error / overshoot",
  counter_strafe: "Shooting while moving",
  hold_swing: "Slow first shot",
  calibration_flicks: "Warm-up",
  anti_flash: "Anti-flash",
  tracking: "Tracking",
};

/** Params for a template from a report: severity from its weight, aim bias for placement drills. */
export function paramsFor(template: DrillTemplate, weight: number, report?: WeaknessReport | null): TemplateParams {
  const p: TemplateParams = { severity: severityFromZ(weight) };
  if (report && template === "pre_aim_map") {
    p.yawBiasDeg = Math.max(-90, Math.min(90, report.bias.yawMeanDeg));
    p.pitchBiasDeg = Math.max(-90, Math.min(90, report.bias.pitchMeanDeg));
  }
  return p;
}

/** "Train this" for a whole report: one drill per distinct weakness, strongest first, at most 3. */
export function drillsForReport(report: WeaknessReport, ctx: Omit<ChoiceContext, "map">): DrillChoice[] {
  const weights = templateWeights(report);
  const order = (Object.entries(weights) as [DrillTemplate, number][])
    .filter(([, v]) => v > 0)
    .sort((a, b) => b[1] - a[1] || a[0].localeCompare(b[0]))
    .slice(0, 3);
  return order.map(([t, v]) =>
    chooseDrill(t, paramsFor(t, v, report), { ...ctx, map: report.match.map }, `${WHY[t]} (z ${v.toFixed(1)})`),
  );
}

/** "Train this" for one clip. */
export function drillForClip(
  clip: { dominant: MetricName; z: number },
  ctx: ChoiceContext,
  report?: WeaknessReport | null,
): DrillChoice {
  const t = TEMPLATE_FOR_METRIC[clip.dominant];
  return chooseDrill(t, paramsFor(t, clip.z, report), ctx, `${WHY[t]} (z ${clip.z.toFixed(1)})`);
}
