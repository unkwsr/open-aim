import { toZones, ZONE_CLASSES } from "./zones.js";
import { readFile } from "node:fs/promises";
import { join } from "node:path";
import { DuckDBInstance, type DuckDBConnection } from "@duckdb/node-api";
import { z } from "zod";
import { DERIVED } from "../vrfkit/runner.js";
import { INTERNAL } from "../settings.js";
import { groupSpotted } from "../visibility.js";
import type { DamageEvent, Debuff, Zone, MatchData, MovementRow, PlayerInfo, RoundInfo, ShotEvent, SpottedEvent } from "./types.js";

/** Boundary schemas for the JSON side files (only the fields we read). */
const Manifest = z.object({
  replay_build: z.string().nullish(),
  /** VALORANT writes the match id here. */
  friendly_name: z.string().nullish(),
  level_names_and_times: z.unknown().optional(),
  header: z.object({ guid: z.string().nullish() }).passthrough().nullish(),
  players: z
    .array(
      z.object({
        subject: z.string().nullish(),
        character_net_guid: z.number().nullish(),
        character_net_guids: z.array(z.number()).nullish(),
      }).passthrough(),
    )
    .default([]),
}).passthrough();

const Gunfight = z.object({
  ammo: z.array(
    z.object({
      time_ms: z.number(),
      subject: z.string().nullish(),
      resource: z.string().nullish(),
      delta: z.number().nullish(),
      equippable_name: z.string().nullish(),
    }).passthrough(),
  ),
}).passthrough();

const Profiles = z.object({
  players: z.array(
    z.object({ subject: z.string().nullish(), loadout: z.object({ character_id: z.string().nullish() }).passthrough().nullish() }).passthrough(),
  ),
}).passthrough();

export interface IngestOptions {
  exportDir: string;
  /** Stable id for this match; defaults to the match id in the replay header. */
  matchId?: string;
  /** Agent UUID (lower-case) → display name, from Coach's cached valorant-api data. */
  agentNames?: Record<string, string>;
}

const sqlPath = (p: string) => `'${p.replaceAll("\\", "/").replaceAll("'", "''")}'`;

async function rows(conn: DuckDBConnection, sql: string): Promise<Record<string, unknown>[]> {
  return (await conn.runAndReadAll(sql)).getRowObjectsJS() as Record<string, unknown>[];
}

const num = (v: unknown) => (v === null || v === undefined ? null : Number(v));
const str = (v: unknown) => (v === null || v === undefined ? null : String(v));

/**
 * Read a vrfkit export directory into MatchData. DuckDB reads the Parquet
 * files (columnar, fast); only the columns the analysis needs are loaded.
 * Persisting into coach.duckdb is the data layer's job (T5).
 */
export async function ingestExport(opts: IngestOptions): Promise<MatchData> {
  const dir = opts.exportDir;
  const manifest = Manifest.parse(JSON.parse(await readFile(join(dir, "manifest.json"), "utf8")));
  const gunfight = Gunfight.parse(JSON.parse(await readFile(join(dir, DERIVED.gunfight), "utf8")));
  const profiles = await readFile(join(dir, DERIVED.profiles), "utf8")
    .then((t) => Profiles.parse(JSON.parse(t)))
    .catch(() => null);

  // Never fall back to a shared placeholder: matches would overwrite each other.
  const matchId = opts.matchId ?? (manifest.friendly_name || manifest.header?.guid);
  if (!matchId) throw new Error("the replay export has no match id");

  const db = await DuckDBInstance.create(":memory:");
  const conn = await db.connect();
  try {
    const movement = (await rows(
      conn,
      `SELECT CAST(time_ms AS DOUBLE) t, CAST(character_net_guid AS BIGINT) g,
              pos_x, pos_y, pos_z, yaw, pitch, vel_x, vel_y, vel_z
         FROM read_parquet(${sqlPath(join(dir, "movement.parquet"))}) ORDER BY time_ms`,
    )).map(
      (r): MovementRow => ({
        time_ms: Number(r.t),
        character_net_guid: Number(r.g),
        pos_x: Number(r.pos_x),
        pos_y: Number(r.pos_y),
        pos_z: Number(r.pos_z),
        yaw: Number(r.yaw),
        pitch: Number(r.pitch),
        vel_x: Number(r.vel_x),
        vel_y: Number(r.vel_y),
        vel_z: Number(r.vel_z),
      }),
    );

    const damage = (await rows(
      conn,
      `SELECT CAST(time_ms AS DOUBLE) t, victim_subject, damager_subject, weapon_name,
              origin_x, origin_y, origin_z, impact_x, impact_y, impact_z, bone,
              damage_dealt, killed
         FROM read_parquet(${sqlPath(join(dir, DERIVED.damage))}) ORDER BY time_ms`,
    )).map(
      (r): DamageEvent => ({
        time_ms: Number(r.t),
        victim_subject: str(r.victim_subject),
        damager_subject: str(r.damager_subject),
        weapon_name: str(r.weapon_name),
        origin: r.origin_x == null ? null : { x: Number(r.origin_x), y: Number(r.origin_y), z: Number(r.origin_z) },
        impact: r.impact_x == null ? null : { x: Number(r.impact_x), y: Number(r.impact_y), z: Number(r.impact_z) },
        bone: str(r.bone),
        damage: num(r.damage_dealt),
        killed: r.killed === true,
      }),
    );

    const roundsFile = sqlPath(join(dir, DERIVED.rounds));
    // Result columns came with newer vrfkit packs; read them only when the file has them.
    const roundCols = new Set((await rows(conn, `DESCRIBE SELECT * FROM read_parquet(${roundsFile})`)).map((r) => String(r.column_name)));
    const opt = (col: string, cast: string) => (roundCols.has(col) ? `CAST(${col} AS ${cast})` : `NULL`) + ` ${col}`;
    const roundRows = await rows(
      conn,
      `SELECT CAST(round_number AS INTEGER) n, CAST(start_ms AS DOUBLE) s, CAST(post_round_ms AS DOUBLE) e,
              ${opt("winning_team", "VARCHAR")}, ${opt("attacker_team", "VARCHAR")}, ${opt("planter_guid", "BIGINT")}, ${opt("defuser_guid", "BIGINT")}
         FROM read_parquet(${roundsFile}) WHERE start_ms IS NOT NULL ORDER BY start_ms`,
    );
    const rounds: RoundInfo[] = roundRows.map((r, i) => ({
      round: r.n == null ? i + 1 : Number(r.n),
      start_ms: Number(r.s),
      end_ms: num(r.e),
      ...(roundCols.has("winning_team") ? { winning_team: str(r.winning_team), attacker_team: str(r.attacker_team) } : {}),
      ...(roundCols.has("planter_guid") ? { planter_guid: num(r.planter_guid), defuser_guid: num(r.defuser_guid) } : {}),
    }));

    const shots: ShotEvent[] = gunfight.ammo
      .flatMap((a) =>
        a.subject && a.resource === "MagazineAmmo" && a.delta && a.delta < 0
          ? [{ time_ms: a.time_ms, subject: a.subject, weapon_name: a.equippable_name ?? null, count: -a.delta }]
          : [],
      );

    const spotted = await readSpotted(conn, join(dir, "fields.parquet"));
    const debuffs = await readDebuffs(conn, join(dir, "fields.parquet"));

    const agentOf = new Map<string, string>();
    for (const p of profiles?.players ?? []) {
      const id = p.loadout?.character_id?.toLowerCase();
      if (p.subject && id) agentOf.set(p.subject, opts.agentNames?.[id] ?? id);
    }
    const players: PlayerInfo[] = manifest.players.flatMap((p) => {
      const subject = p.subject;
      if (!subject) return [];
      return [{
        subject,
        character_net_guids: p.character_net_guids?.length
          ? p.character_net_guids
          : p.character_net_guid
            ? [p.character_net_guid]
            : [],
        agent: agentOf.get(subject) ?? null,
        team: null,
      }];
    });

    return {
      match_id: matchId,
      map: mapName(manifest.level_names_and_times),
      build: manifest.replay_build ?? null,
      players,
      rounds,
      movement,
      damage,
      shots,
      spotted,
      debuffs,
      zones: await readZones(conn, join(dir, "actors.parquet")),
    };
  } finally {
    conn.closeSync();
    db.closeSync();
  }
}

/**
 * Death-reveal rows from fields.parquet (vrfkit's measured array route, 0.9.0+).
 * Optional: a missing file, column or route gives [] and visibility falls back
 * to the wall check.
 */
async function readSpotted(conn: DuckDBConnection, path: string): Promise<SpottedEvent[]> {
  try {
    const r = await rows(
      conn,
      `SELECT CAST(time_ms AS DOUBLE) t, CAST(packet_id AS BIGINT) p, CAST(value_i64 AS BIGINT) g
         FROM read_parquet(${sqlPath(path)})
        WHERE field_name LIKE 'SoundTheAlarm.SpottedCharactersOnDeath[%].SpottedCharacter'`,
    );
    return groupSpotted(r.map((x) => ({ time_ms: Number(x.t), packet_id: Number(x.p), guid: num(x.g) })));
  } catch {
    return [];
  }
}

/**
 * Blinds (flash, leer …) and concussions per pawn. A blind row holds its length; a concussion holds start and
 * end on the server clock, so only the difference is used. Turning away cuts a flash to a few ms: not a debuff.
 * Optional like readSpotted: no fields, no debuffs.
 */
async function readDebuffs(conn: DuckDBConnection, path: string): Promise<Debuff[]> {
  try {
    const r = await rows(
      conn,
      `WITH f AS (
         SELECT CAST(time_ms AS DOUBLE) t, packet_id p, object_net_guid o, CAST(actor_net_guid AS BIGINT) g, group_path, field_name, value_f64 v
           FROM read_parquet(${sqlPath(path)})
          WHERE field_name IN ('LongestActiveBlindDuration', 'ConcussStartTime', 'ConcussEndTime'))
       SELECT 'blind' k, t, g, v s FROM f WHERE field_name = 'LongestActiveBlindDuration' AND group_path LIKE '%BlindManagerComponent'
       UNION ALL
       SELECT 'concuss' k, a.t, a.g, b.v - a.v s FROM f a JOIN f b ON a.p = b.p AND a.o = b.o AND b.field_name = 'ConcussEndTime'
        WHERE a.field_name = 'ConcussStartTime' AND a.v > 0
       ORDER BY t`,
    );
    return r.flatMap((x): Debuff[] => {
      const s = Number(x.s);
      if (!(s >= INTERNAL.minDebuffS)) return [];
      return [{ kind: x.k === "blind" ? "blind" : "concuss", character_net_guid: Number(x.g), start_ms: Number(x.t), end_ms: Number(x.t) + s * 1000 }];
    });
  } catch {
    return [];
  }
}

/** Smokes and walls: from the actor's open to its close. Optional like readSpotted. */
async function readZones(conn: DuckDBConnection, path: string): Promise<Zone[]> {
  try {
    const r = await rows(
      conn,
      `WITH a AS (
         SELECT CAST(time_ms AS DOUBLE) t, actor_net_guid g, event, regexp_extract(class_path, '[^/.]+$') c, spawn_x, spawn_y, spawn_z, spawn_yaw
           FROM read_parquet(${sqlPath(path)}))
       SELECT c, t, spawn_x, spawn_y, spawn_z, spawn_yaw,
              (SELECT min(b.t) FROM a b WHERE b.g = a.g AND b.event = 'close' AND b.t >= a.t) e
         FROM a WHERE event = 'open' AND spawn_x IS NOT NULL AND c IN (${ZONE_CLASSES.map((c) => `'${c}'`).join(", ")}) ORDER BY t`,
    );
    return toZones(r.map((x) => ({ cls: String(x.c), x: Number(x.spawn_x), y: Number(x.spawn_y), z: Number(x.spawn_z), yaw: Number(x.spawn_yaw ?? 0), start: Number(x.t), end: num(x.e) })));
  } catch {
    return [];
  }
}

/** "/Game/Maps/Ascent/Ascent" → "Ascent". Accepts the manifest's list or map shape. */
export function mapName(levels: unknown): string | null {
  const names: string[] = [];
  const visit = (v: unknown) => {
    if (typeof v === "string") names.push(v);
    else if (Array.isArray(v)) v.forEach(visit);
    else if (v && typeof v === "object") {
      for (const [k, x] of Object.entries(v)) {
        names.push(k);
        visit(x);
      }
    }
  };
  visit(levels);
  for (const n of names) {
    const m = /\/Maps\/([^/]+)\//i.exec(n);
    const name = m?.[1];
    if (name && !/menu|lobby/i.test(name)) return name;
  }
  return null;
}
