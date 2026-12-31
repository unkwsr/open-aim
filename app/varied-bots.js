// varied-bots-v1: which scenes have bots that fight, and whether a round plays them with the varied habits.
// The engine reads rules.variedBots (native/engine/sim/src/drill_personality.cpp).
const KEY = "aim-varied-bots-v1";

// Hunters and Aim Rush bots (live 2), but not Fast Reflex Rush (fight 3: they only run at you), and the
// Iso duel (live 3). Mirror bots (live 1) copy you and stay as they are.
function hasFightBots(doc) {
  for (const actor of Array.isArray(doc?.actors) ? doc.actors : []) {
    for (const b of Array.isArray(actor?.behaviors) ? actor.behaviors : []) {
      if (b?.kind === "replay" && (b.live === 3 || (b.live === 2 && b.fight !== 3))) return true;
    }
  }
  return false;
}

// Sets or clears the rule on the scene about to be played. Returns true when the round is varied.
function apply(doc, storage) {
  if (!doc || typeof doc !== "object" || !doc.rules) return false;
  const on = storage?.[KEY] !== "classic" && hasFightBots(doc);
  if (on) doc.rules.variedBots = true;
  else delete doc.rules.variedBots;
  return on;
}

module.exports = { KEY, hasFightBots, apply };
