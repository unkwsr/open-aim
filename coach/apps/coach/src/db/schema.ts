/**
 * DuckDB schema for %APPDATA%\VaimCoach\coach.duckdb.
 * Times are epoch ms (BIGINT) to match contracts' EpochMs and avoid time-zone handling.
 * Migrations are append-only: never edit a shipped entry, add a new one.
 */
export const MIGRATIONS: readonly string[] = [
  /* v1 */ `
  -- One row per .vrf seen (by content). match_id is known once vrfkit has read the header.
  CREATE TABLE replay_files (
    sha256        VARCHAR PRIMARY KEY,
    source_path   VARCHAR NOT NULL,
    file_size     BIGINT  NOT NULL,
    match_id      VARCHAR,
    status        VARCHAR NOT NULL,
    status_detail VARCHAR,
    added_at      BIGINT  NOT NULL,
    updated_at    BIGINT  NOT NULL
  );
  CREATE TABLE replays (
    match_id      VARCHAR PRIMARY KEY,
    source_path   VARCHAR NOT NULL,
    source_sha256 VARCHAR,
    status        VARCHAR NOT NULL,
    status_detail VARCHAR,
    game_build    VARCHAR,
    map           VARCHAR,
    mode          VARCHAR,
    played_at     BIGINT,
    added_at      BIGINT  NOT NULL,
    analyzed_at   BIGINT,
    score         VARCHAR,
    rounds        INTEGER,
    report        JSON
  );
  CREATE TABLE players (
    match_id   VARCHAR NOT NULL,
    net_guid   VARCHAR NOT NULL,
    subject    VARCHAR,
    riot_id    VARCHAR,
    agent      VARCHAR,
    team       VARCHAR,
    is_me      BOOLEAN NOT NULL,
    PRIMARY KEY (match_id, net_guid)
  );
  CREATE TABLE calibrations (
    match_id VARCHAR PRIMARY KEY,
    data     JSON NOT NULL
  );
  CREATE TABLE engagements (
    id             VARCHAR PRIMARY KEY,
    match_id       VARCHAR NOT NULL,
    round          INTEGER NOT NULL,
    enemy_guid     VARCHAR NOT NULL,
    enemy_agent    VARCHAR,
    weapon         VARCHAR,
    first_sight_ms DOUBLE  NOT NULL,
    first_shot_ms  DOUBLE,
    first_dmg_ms   DOUBLE,
    end_ms         DOUBLE  NOT NULL,
    replay_ms      DOUBLE  NOT NULL,
    first_bullet   VARCHAR NOT NULL,
    outcome        VARCHAR NOT NULL
  );
  CREATE INDEX engagements_match ON engagements(match_id);
  -- Long format so baselines are one median()/mad() query per metric.
  CREATE TABLE metrics (
    engagement_id VARCHAR NOT NULL,
    metric        VARCHAR NOT NULL,
    value         DOUBLE,
    PRIMARY KEY (engagement_id, metric)
  );
  CREATE TABLE clips (
    id            VARCHAR PRIMARY KEY,
    match_id      VARCHAR NOT NULL,
    engagement_id VARCHAR NOT NULL,
    rank          INTEGER NOT NULL,
    round         INTEGER NOT NULL,
    t_round       VARCHAR NOT NULL,
    t_replay_ms   DOUBLE  NOT NULL,
    enemy_agent   VARCHAR,
    weapon        VARCHAR,
    dominant      VARCHAR NOT NULL,
    value         DOUBLE  NOT NULL,
    z             DOUBLE  NOT NULL,
    score         DOUBLE  NOT NULL,
    outcome       VARCHAR NOT NULL,
    line          VARCHAR NOT NULL
  );
  CREATE INDEX clips_match ON clips(match_id);
  -- Kept apart from clips so re-analysis never loses a review.
  CREATE TABLE reviews (
    clip_id     VARCHAR PRIMARY KEY,
    reviewed_at BIGINT NOT NULL,
    note        VARCHAR
  );
  CREATE TABLE baselines (
    metric      VARCHAR PRIMARY KEY,
    median      DOUBLE  NOT NULL,
    mad         DOUBLE  NOT NULL,
    n           INTEGER NOT NULL,
    provisional BOOLEAN NOT NULL,
    updated_at  BIGINT  NOT NULL
  );
  -- RoundResult has no id; (code, at) identifies a round.
  CREATE TABLE trainer_rounds (
    code            VARCHAR NOT NULL,
    at_ms           BIGINT  NOT NULL,
    name            VARCHAR,
    score           DOUBLE  NOT NULL,
    accuracy        DOUBLE,
    duration_ms     DOUBLE,
    playlist_id     VARCHAR,
    playlist_run_id VARCHAR,
    PRIMARY KEY (code, at_ms)
  );
  CREATE TABLE drills_created (
    code       VARCHAR PRIMARY KEY,      -- shareCode
    name       VARCHAR NOT NULL,
    template   VARCHAR,
    params     JSON,
    drill      JSON NOT NULL,            -- AiDrill as written
    created_at BIGINT NOT NULL,
    undone_at  BIGINT
  );
  CREATE TABLE playlists_created (
    id         VARCHAR PRIMARY KEY,
    name       VARCHAR NOT NULL,
    kind       VARCHAR NOT NULL,         -- playlist | warmup
    playlist   JSON NOT NULL,            -- AiPlaylist as written
    created_at BIGINT NOT NULL,
    undone_at  BIGINT
  );
  CREATE TABLE undo_snapshots (
    id          VARCHAR PRIMARY KEY,
    at_ms       BIGINT  NOT NULL,
    kind        VARCHAR NOT NULL,
    op          VARCHAR NOT NULL,
    target_id   VARCHAR NOT NULL,
    target_name VARCHAR NOT NULL,
    before      JSON,
    after       JSON
  );
  CREATE TABLE inbox_results (
    id         VARCHAR PRIMARY KEY,
    tool       VARCHAR NOT NULL,
    applied_at BIGINT  NOT NULL,
    ok         BOOLEAN NOT NULL,
    error      VARCHAR
  );
  `,
  /* v2 */ `ALTER TABLE replays ADD COLUMN duration_ms BIGINT;`,
  /* v3 */ `
  -- Trainer rounds with aim detail (bridge → aimRound). (code, at) is the same key as trainer_rounds;
  -- a "native" round replaces a "record" one of the same key, never the other way round.
  CREATE TABLE aim_rounds (
    code    VARCHAR NOT NULL,
    at_ms   BIGINT  NOT NULL,
    source  VARCHAR NOT NULL,
    round   JSON    NOT NULL,            -- AimRound as received
    PRIMARY KEY (code, at_ms)
  );
  `,
  /* v4 */ `
  -- Bounded aim storage (aim-retention.ts): rounds outside the newest 500 / last 90 days are rolled up — targets
  -- emptied, the per-round values the profile needs kept in summary. detail = the stored round still has targets.
  ALTER TABLE aim_rounds ADD COLUMN detail BOOLEAN DEFAULT false;
  ALTER TABLE aim_rounds ADD COLUMN summary JSON;
  UPDATE aim_rounds SET detail = coalesce(json_array_length(round, '$.targets'), 0) > 0;
  `,
];
