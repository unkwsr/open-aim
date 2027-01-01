// Rebase the lane through the current position so changing the facing direction
// never teleports the bot or makes it chase a rotated endpoint. Scalar travel
// preserves the width, pauses, bursts and reversals from the original route.
export function facingWaypoints(state, bot, player, points, span) {
  const [first, last, ax, az] = span || [];
  if (!player || !span || state.index <= first || state.index > last) {
    delete state.facingStrafe;
    return points;
  }
  const p = bot.position, origin = points[first];
  let lane = state.facingStrafe;
  if (!lane || lane.born !== bot.bornTick) {
    lane = state.facingStrafe = {
      born: bot.bornTick, at: (p.x - origin.x) * ax + (p.z - origin.z) * az,
      x: p.x, z: p.z, ax, az,
    };
  } else {
    lane.at += (p.x - lane.x) * lane.ax + (p.z - lane.z) * lane.az;
  }
  const dx = player.x - p.x, dz = player.z - p.z, distance = Math.hypot(dx, dz);
  if (distance > 1e-6) { lane.ax = -dz / distance; lane.az = dx / distance; }
  lane.x = p.x; lane.z = p.z;
  return points.map((q, index) => {
    if (index < first || index > last) return q;
    const offset = (q.x - origin.x) * ax + (q.z - origin.z) * az - lane.at;
    return { x: p.x + lane.ax * offset, y: q.y, z: p.z + lane.az * offset };
  });
}
