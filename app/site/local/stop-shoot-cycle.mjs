const crossing = bot => !!(bot.behavior.path || bot.behavior.cross);
const peekState = bot => (bot.behavior.cross || bot.behavior.path)?.peekFight;

// Called before route pauses/advancement. Only the open A-D portion participates
// in combat; the approach and return to cover always complete uninterrupted.
export function preparePeekCombat(rule, bot, frame, dt, route) {
  if (!rule.peekCombat) return false;
  delete bot.combatHold;
  const { at, last, hold, firstShotChance = .5 } = rule.peekCombat;
  route.peekApproaching = route.index <= at || route.index > last + 1;
  if (!bot.alive || route.index <= at || route.index > last + 1) {
    delete route.peekFight;
    return false;
  }
  let fight = route.peekFight;
  if (!fight || fight.born !== bot.bornTick) {
    const first = !!bot.behavior.shooter && (hold || bot.rng.next() < firstShotChance);
    fight = route.peekFight = { born: bot.bornTick, phase: first ? 'first' : 'ad',
      shots: 0, stop: route.index, until: route.pauseUntil ?? frame.elapsed };
  }
  if (route.index > last) {
    // Last A-D pause is still in the open; returning starts after that pause.
    if (!(route.pauseUntil > frame.elapsed) && fight.phase === 'ad') {
      fight.phase = 'return';
      return false;
    }
  }
  if (fight.phase === 'ad' && route.index !== fight.stop) {
    fight.stop = route.index;
    if (bot.behavior.shooter && route.pauseUntil > frame.elapsed) {
      fight.phase = 'burst'; fight.shots = 0; fight.until = route.pauseUntil;
    }
  }
  if (fight.phase === 'first' || fight.phase === 'burst') {
    if (frame.elapsed >= fight.until || !bot.behavior.shooter) { fight.phase = 'ad'; return false; }
    route.speed = 0;
    return true;
  }
  return false;
}

export function stopShootReady(rule, bot, frame, dt, state) {
  const peek = peekState(bot);
  if (peek) return frame.elapsed < peek.until && (peek.phase === 'first' || peek.phase === 'burst');
  // Before reaching the landing point the route already has a shooter gate.
  if ((bot.behavior.cross || bot.behavior.path)?.peekApproaching) return false;
  if (state.stopBorn !== bot.bornTick) {
    state.stopBorn = bot.bornTick;
    state.stopShots = 0;
    state.stopMoveUntil = -1;
  }
  if (rule.engage !== 'move' && crossing(bot) && frame.tick < state.stopMoveUntil) {
    delete bot.combatHold;
    return false;
  }
  return true;
}

export function stopShootFired(rule, bot, frame, dt, state) {
  const peek = peekState(bot);
  if (peek) {
    ++peek.shots;
    delete bot.combatHold;
    return;
  }
  if (rule.engage === 'move' || !crossing(bot)) return;
  state.stopShots = (state.stopShots || 0) + 1;
  if (state.stopShots < 3) return;
  state.stopShots = 0;
  state.stopMoveUntil = frame.tick + Math.max(1, Math.round(bot.rng.range(.3, .65) / dt));
  delete bot.combatHold;
}
