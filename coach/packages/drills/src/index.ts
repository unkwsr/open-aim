/** T4 Drills + Warmups. Owner: packages/drills. */
export const PACKAGE = "drills";

export { AI_PREFIX, aiName, fileNameFor, isOurs, MAX_DESCRIPTION, MAX_DRILL_NAME, MAX_PLAYLIST_NAME } from "./naming.js";
export { playlistIdFor, sceneHashFor, shareCodeFor, stamp } from "./ids.js";
export { mapIdOf, mapNameOf } from "./maps.js";
export { buildScenario, parseDoc, AI_SORT, AUTHOR, type SceneDoc } from "./scenario.js";
export { MOMENT_HZ, momentDrill, type MomentInput } from "./moment.js";
export { generateDrill, severityFromZ, TemplateParams, TEMPLATES } from "./templates.js";
export { checkGenerated, checkScenarioFiles, assertWritable, type CheckResult, type GeneratedCheckOptions, type ScenarioFile } from "./validator.js";
export {
  chooseDrill,
  codeOf,
  drillForClip,
  drillsForReport,
  paramsFor,
  pickAntiFlash,
  pickPreAim,
  templateWeights,
  type ChoiceContext,
  type DrillChoice,
  type TemplateWeights,
} from "./plan.js";
export { buildWarmup, makePlaylist, WARMUP_NAME, type Warmup, type WarmupBlock, type WarmupInput } from "./warmup.js";
export { NotOursError, planWrite, undoWrite, type Target, type Write } from "./undo.js";
