// Curve sampling shared by the weapon extractor and the trace checker.
//
// The weapon fire, movement error and damage tables use upstream's array form
// [t, v, interp, arrive, leave]. This is yn() from BiMsX6Xn.js 5982-6009 at f74986c, kept in
// one place so the extractor's derived previews and the trace check cannot drift apart.

export function sampleArrayCurve(curve, time) {
  if (curve.length === 0) return 0;
  if (curve.length === 1 || time <= curve[0][0]) return curve[0][1];
  const last = curve[curve.length - 1];
  if (time >= last[0]) return last[1];
  let low = 0;
  let high = curve.length - 1;
  while (high - low > 1) {
    const middle = (low + high) >> 1;
    if (curve[middle][0] <= time) low = middle;
    else high = middle;
  }
  const from = curve[low];
  const to = curve[high];
  const span = to[0] - from[0];
  const ratio = span > 0 ? (time - from[0]) / span : 0;
  if (from[2] === 'Linear') return from[1] + (to[1] - from[1]) * ratio;
  if (from[2] === 'Cubic') {
    const v0 = from[1];
    const v1 = to[1];
    const c1 = v0 + (from[4] * span) / 3;
    const c2 = v1 - (to[3] * span) / 3;
    const inverse = 1 - ratio;
    return (
      inverse * inverse * inverse * v0 +
      3 * inverse * inverse * ratio * c1 +
      3 * inverse * ratio * ratio * c2 +
      ratio * ratio * ratio * v1
    );
  }
  return from[1];
}
