import { mkdtemp, readFile, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { DuckDBInstance } from "@duckdb/node-api";
import { afterAll, beforeAll, describe, expect, it } from "vitest";
import { analyzeMatch } from "../src/analyze.js";
import { ingestExport, mapName } from "../src/ingest/parquet.js";
import type { MatchData } from "../src/ingest/types.js";
import { DERIVED } from "../src/vrfkit/runner.js";
import { ME, standardMatch } from "./synth.js";

const sql = (p: string) => `'${p.replaceAll("\\", "/")}'`;

/** Write a synthetic match in vrfkit's export layout (Parquet via DuckDB + JSON side files). */
async function writeExport(dir: string, m: MatchData): Promise<void> {
  const tmp = async (name: string, rows: unknown[]) => {
    const p = join(dir, `${name}.tmp.json`);
    await writeFile(p, JSON.stringify(rows));
    return p;
  };
  const mv = await tmp("movement", m.movement);
  const dmg = await tmp(
    "damage",
    m.damage.map((d) => ({
      time_ms: d.time_ms, victim_subject: d.victim_subject, damager_subject: d.damager_subject,
      weapon_name: d.weapon_name, bone: d.bone, damage_dealt: d.damage, killed: d.killed,
      origin_x: d.origin?.x, origin_y: d.origin?.y, origin_z: d.origin?.z,
      impact_x: d.impact?.x, impact_y: d.impact?.y, impact_z: d.impact?.z,
    })),
  );
  const rd = await tmp("rounds", m.rounds.map((r) => ({ round_number: r.round, start_ms: r.start_ms, post_round_ms: r.end_ms })));
  const db = await DuckDBInstance.create(":memory:");
  const c = await db.connect();
  await c.run(`COPY (SELECT CAST(time_ms AS UINTEGER) time_ms, 0::UINTEGER packet_id, CAST(character_net_guid AS UINTEGER) character_net_guid,
    pos_x::FLOAT pos_x, pos_y::FLOAT pos_y, pos_z::FLOAT pos_z, yaw::FLOAT yaw, pitch::FLOAT pitch,
    vel_x::FLOAT vel_x, vel_y::FLOAT vel_y, vel_z::FLOAT vel_z FROM read_json_auto(${sql(mv)}))
    TO ${sql(join(dir, "movement.parquet"))} (FORMAT parquet)`);
  await c.run(`COPY (SELECT * REPLACE (CAST(time_ms AS BIGINT) AS time_ms) FROM read_json_auto(${sql(dmg)}))
    TO ${sql(join(dir, DERIVED.damage))} (FORMAT parquet)`);
  await c.run(`COPY (SELECT CAST(round_number AS INTEGER) round_number, CAST(start_ms AS BIGINT) start_ms, CAST(post_round_ms AS BIGINT) post_round_ms
    FROM read_json_auto(${sql(rd)})) TO ${sql(join(dir, DERIVED.rounds))} (FORMAT parquet)`);
  // fields.parquet: one death reveal (two characters + a null reference) and an unrelated row.
  await c.run(`COPY (SELECT * FROM (VALUES
      (2650::UINTEGER, 7::UINTEGER, 'SoundTheAlarm.SpottedCharactersOnDeath[0].SpottedCharacter', 201::BIGINT),
      (2650::UINTEGER, 7::UINTEGER, 'SoundTheAlarm.SpottedCharactersOnDeath[0].CharacterPosition', NULL),
      (2650::UINTEGER, 7::UINTEGER, 'SoundTheAlarm.SpottedCharactersOnDeath[1].SpottedCharacter', 202::BIGINT),
      (2650::UINTEGER, 7::UINTEGER, 'SoundTheAlarm.SpottedCharactersOnDeath[2].SpottedCharacter', 0::BIGINT),
      (3000::UINTEGER, 9::UINTEGER, 'Health', 100::BIGINT)
    ) AS t(time_ms, packet_id, field_name, value_i64)) TO ${sql(join(dir, "fields.parquet"))} (FORMAT parquet)`);
  c.closeSync();
  db.closeSync();
  await writeFile(
    join(dir, "manifest.json"),
    JSON.stringify({
      replay_build: m.build,
      header: { guid: m.match_id },
      level_names_and_times: { "/Game/Maps/Menu/MainMenu": 0, [`/Game/Maps/${m.map}/${m.map}`]: 1 },
      players: m.players.map((p) => ({ actor_net_guid: 1, subject: p.subject, character_net_guid: p.character_net_guids[0], character_net_guids: p.character_net_guids })),
    }),
  );
  await writeFile(
    join(dir, DERIVED.gunfight),
    JSON.stringify({
      ammo: [
        ...m.shots.map((s) => ({ time_ms: s.time_ms, subject: s.subject, resource: "MagazineAmmo", delta: -s.count, equippable_name: s.weapon_name })),
        { time_ms: 5, subject: ME, resource: "MagazineAmmo", delta: 25, equippable_name: "Vandal" }, // reload: not a shot
        { time_ms: 6, subject: ME, resource: "ReserveAmmo", delta: -25, equippable_name: "Vandal" },
      ],
    }),
  );
  await writeFile(
    join(dir, DERIVED.profiles),
    JSON.stringify({ players: m.players.map((p) => ({ subject: p.subject, loadout: { character_id: `uuid-${p.agent}` } })) }),
  );
}

describe("ingest", () => {
  let dir: string;
  const original = standardMatch();
  beforeAll(async () => {
    dir = await mkdtemp(join(tmpdir(), "replay-ingest-"));
    await writeExport(dir, original);
  });
  afterAll(() => rm(dir, { recursive: true, force: true }));

  it("reads a vrfkit export back into the same MatchData", async () => {
    const agentNames = Object.fromEntries(original.players.map((p) => [`uuid-${p.agent}`.toLowerCase(), p.agent ?? ""]));
    const m = await ingestExport({ exportDir: dir, agentNames });
    expect(m.match_id).toBe(original.match_id);
    expect(m.map).toBe("Ascent");
    expect(m.players).toEqual(original.players);
    expect(m.rounds).toEqual(original.rounds);
    expect(m.shots).toEqual(original.shots);
    expect(m.damage).toEqual(original.damage);
    expect(m.movement.length).toBe(original.movement.length);
    expect(m.spotted).toEqual([{ time_ms: 2650, characters: [201, 202] }]);
    // Parquet stores f32: the analysis must still agree.
    const a = analyzeMatch({ match: m, meSubject: ME });
    const b = analyzeMatch({ match: original, meSubject: ME });
    if (a.status !== "ok" || b.status !== "ok") throw new Error("analysis failed");
    expect(a.report.clips.map((c) => c.line)).toEqual(b.report.clips.map((c) => c.line));
  });

  it("takes the match id from friendly_name and refuses an export without one", async () => {
    const p = join(dir, "manifest.json");
    const text = await readFile(p, "utf8");
    const { header: _h, ...rest } = JSON.parse(text) as Record<string, unknown>;
    try {
      await writeFile(p, JSON.stringify({ ...rest, friendly_name: "match-from-replay" }));
      expect((await ingestExport({ exportDir: dir })).match_id).toBe("match-from-replay");
      await writeFile(p, JSON.stringify(rest));
      await expect(ingestExport({ exportDir: dir })).rejects.toThrow("no match id");
    } finally {
      await writeFile(p, text);
    }
  });

  it("reads round winners and spike carriers when the parser pack has them", async () => {
    const d = await mkdtemp(join(tmpdir(), "replay-ingest-rounds-"));
    try {
      await writeExport(d, original);
      const db = await DuckDBInstance.create(":memory:");
      const c = await db.connect();
      await c.run(`COPY (SELECT * FROM (VALUES (0, 1000::BIGINT, 2000::BIGINT, 'Red', 'Blue', 201::BIGINT, NULL::BIGINT),
          (1, 3000::BIGINT, 4000::BIGINT, 'Blue', 'Blue', NULL::BIGINT, NULL::BIGINT))
        AS t(round_number, start_ms, post_round_ms, winning_team, attacker_team, planter_guid, defuser_guid))
        TO ${sql(join(d, DERIVED.rounds))} (FORMAT parquet)`);
      c.closeSync();
      db.closeSync();
      const m = await ingestExport({ exportDir: d });
      expect(m.rounds).toEqual([
        { round: 0, start_ms: 1000, end_ms: 2000, winning_team: "Red", attacker_team: "Blue", planter_guid: 201, defuser_guid: null },
        { round: 1, start_ms: 3000, end_ms: 4000, winning_team: "Blue", attacker_team: "Blue", planter_guid: null, defuser_guid: null },
      ]);
    } finally {
      await rm(d, { recursive: true, force: true });
    }
  });

  it("parses the map from level names", () => {
    expect(mapName(["/Game/Maps/Menu/MainMenuV2", "/Game/Maps/Bonsai/Bonsai"])).toBe("Bonsai");
    expect(mapName(null)).toBeNull();
  });
});
