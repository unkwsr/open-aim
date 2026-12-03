let traceRun;
const tickSeconds = 1 / 128;

globalThis.__aimTrace = {
  get seed() { return traceRun?.seed ?? 1; },

  frameDelta(dt) {
    if (dt !== tickSeconds) throw Error("Unexpected upstream tick interval: " + dt);
    if (!traceRun?.active) return 0;
    if (settings.phase.current !== "running") {
      throw Error("Upstream left the round in frame " + traceRun.rows.length);
    }
    return dt;
  },

  applyInput() {
    const run = traceRun;
    if (!run?.active) throw Error("Simulation stepped outside the trace");
    const { keys, buttons, mouse } = run.tape[run.rows.length];
    const buttonMask = buttons.reduce((mask, button) => mask | ({ 0: 1, 1: 4, 2: 2 })[button], 0);
    for (const code of run.keys) {
      if (!keys.includes(code)) dom.dispatch("keyup", { code, repeat: false });
    }
    for (const code of keys) {
      if (!run.keys.includes(code)) dom.dispatch("keydown", { code, repeat: false });
    }
    const [movementX, movementY] = mouse;
    if (movementX || movementY) {
      dom.dispatch(mouseRingEvent, { movementX, movementY, pointerType: "mouse" });
    }
    for (const button of run.buttons) {
      if (!buttons.includes(button)) dom.dispatch("mouseup", { button, buttons: buttonMask }, "canvas");
    }
    for (const button of buttons) {
      if (!run.buttons.includes(button)) {
        dom.dispatch("mousedown", { button, buttons: buttonMask }, "canvas");
      }
    }
    run.keys = keys;
    run.buttons = buttons;
  },

  capture(input, snapshot, events, profile, angles) {
    const run = traceRun;
    if (!run?.active) return;
    const { player, tick, ammo } = snapshot;
    // Copy snapshots now. Upstream can reuse vectors and actor state on the next tick.
    run.rows.push(JSON.stringify({
      frame: run.rows.length,
      tick,
      dt: tickSeconds,
      input: { ...run.tape[run.rows.length], resolved: input },
      camera: { ...angles, position: core.bh(player, profile) },
      player,
      ammo,
      bots: snapshot.actors,
      shots: events.filter(event => event.kind === "shot"),
      enemyShots: events.filter(event => event.kind === "enemyShot"),
      spawns: events.filter(event => event.kind === "spawn"),
    }, (_key, value) => {
      if (typeof value !== "number" || Number.isFinite(value)) return value;
      // Upstream uses infinities for inactive timers and unset collision limits.
      return value === Infinity ? "+Infinity" : value === -Infinity ? "-Infinity" : "NaN";
    }));
    if (run.rows.length === run.tape.length) {
      run.active = false;
      run.finish(run.rows.join("\n") + "\n");
    }
  },
};

async function runTrace(doc, tape, seed) {
  if (traceRun) throw Error("This worker already recorded a trace");
  const run = { tape, seed, keys: [], buttons: [], rows: [], active: false };
  traceRun = run;
  instance.setOpening([]);
  if (doc.environment.map) await core.gu.loadMapCollision(doc.environment.map);
  instance.engine.loadScene(doc);
  // Lock only the virtual canvas in worker-game-dom. The host never locks the pointer.
  dom.dispatch("pointerlockchange", { locked: true });
  await instance.engine.restart();
  if (settings.phase.current !== "running") throw Error("Upstream did not start the round");
  return new Promise(resolve => {
    run.finish = resolve;
    run.active = true;
  });
}
