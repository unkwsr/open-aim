// Agents extracted from the player's own VALORANT files that a bot can wear (app/local-agents.js).
// Empty when their art is not on this PC.
export const localAgents = fetch("/api/local/local-agents").then((r) => (r.ok ? r.json() : []))
  .then((list) => list.filter((a) => a.body)).catch(() => []);
