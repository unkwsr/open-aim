const bounded = (value, fallback, min, max) => Math.max(min, Math.min(max, Number.isFinite(value) ? value : fallback));

export function orbitSettings(bot) {
  return {
    radius: bounded(bot.orbitRadius, 4, .5, 30),
    degrees: bounded(bot.orbitArc, 360, 1, 360),
    start: bounded(bot.orbitStart, 0, 0, 359),
    direction: bot.orbitClockwise === false ? -1 : 1,
    facing: bot.orbitFacing === 'tangent' ? 'tangent' : 'player',
  };
}

// The bot marker is the arc's start, so moving it also moves the fixed center.
export function orbitCenter(bot) {
  const { radius, start } = orbitSettings(bot), angle = start * Math.PI / 180;
  return { x: bot.x - radius * Math.cos(angle), y: bot.y || 0, z: bot.z - radius * Math.sin(angle) };
}

export function orbitPlan(bot) {
  const arc = orbitSettings(bot), center = orbitCenter(bot);
  // At most 2 degrees or 25 cm per segment; intermediate points never stop.
  const steps = Math.max(2, Math.ceil(Math.max(arc.degrees / 2, arc.radius * arc.degrees * Math.PI / 180 / .25)));
  const full = arc.degrees === 360, pts = [];
  for (let i = 0; i <= steps; i++) {
    if (full && i === steps) break;
    const angle = (arc.start + arc.direction * arc.degrees * i / steps) * Math.PI / 180;
    pts.push({ x: center.x + arc.radius * Math.cos(angle), y: center.y,
      z: center.z + arc.radius * Math.sin(angle), wait: !full && (i === 0 || i === steps) ? .1 : 0 });
  }
  if (!full) for (let i = steps - 1; i > 0; i--) pts.push({ ...pts[i] });
  return { pts, loop: true, flashAt: -1, hidden: 0, arc: { ...arc, steps },
    ...(arc.facing === 'player' ? { facePlayer: true } : {}) };
}
