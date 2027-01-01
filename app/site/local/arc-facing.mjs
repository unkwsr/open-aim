export function applyArcFacing(rule, bot) {
  const arc = rule.arc, origin = rule.waypoints[0];
  const angle = arc.start * Math.PI / 180;
  const cx = origin.x - arc.radius * Math.cos(angle), cz = origin.z - arc.radius * Math.sin(angle);
  const state = bot.behavior.path || bot.behavior.cross;
  const direction = arc.direction * (arc.degrees < 360 && state.index > arc.steps ? -1 : 1);
  const x = bot.position.x + (bot.offset?.x || 0) - cx, z = bot.position.z + (bot.offset?.z || 0) - cz;
  bot.facingYaw = Math.atan2(-z * direction, x * direction);
  bot.facingPitch = 0;
  delete bot.__aimHold;
}
