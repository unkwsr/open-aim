// VALORANT map display names → the internal map ids VALORANT itself uses (the folder under
// /Game/Maps/). Scenario files store the lowercase form in `mapId` (scenario-format.md).
// This is VALORANT knowledge, not openVaim internals; keep it in sync with valorant-api.com.
const MAP_IDS: Record<string, string> = {
  abyss: "infinity",
  ascent: "ascent",
  bind: "duality",
  breeze: "foxtrot",
  corrode: "rook",
  fracture: "canyon",
  haven: "triad",
  icebox: "port",
  lotus: "jam",
  pearl: "pitt",
  split: "bonsai",
  summit: "plummet",
  sunset: "juliett",
};
const KNOWN_IDS = new Set(Object.values(MAP_IDS));

/**
 * Normalise a map name from anywhere (display name "Haven", internal id "Triad",
 * replay path "/Game/Maps/Triad/Triad") to a scenario `mapId`, or null when unknown.
 */
export function mapIdOf(name: string | null | undefined): string | null {
  if (!name) return null;
  const parts = name.trim().toLowerCase().split(/[\\/]/).filter(Boolean);
  const key = (parts[0] === "game" && parts[1] === "maps" ? parts[2] : parts.at(-1)) ?? "";
  return MAP_IDS[key] ?? (KNOWN_IDS.has(key) ? key : null);
}

/** Display name for a mapId, for drill descriptions ("triad" → "Haven"). */
export function mapNameOf(mapId: string): string {
  const hit = Object.entries(MAP_IDS).find(([, id]) => id === mapId);
  const n = hit ? hit[0] : mapId;
  return n.charAt(0).toUpperCase() + n.slice(1);
}
