import type { FeatureMatrix } from "@vaim-coach/contracts";
import { safeProbe, type Hook } from "./hooks/index.js";

/** Run every probe and build the feature matrix reported to Coach.3). */
export function probeAll(hooks: readonly Hook[]): FeatureMatrix {
  const matrix: FeatureMatrix = {};
  for (const h of hooks) matrix[h.feature] = safeProbe(h);
  return matrix;
}
