# Duel setup tools

Drafts and validates 1v1 Duel setups for the maps in `data/maps.json`. Drafts are review
material for the Creator, not approved data. Output goes to `data/duels/<map>.draft.json`;
Ryan approves setups into `data/duels/<map>.json` later.

```
node tools/duels/verify-coordinates.mjs
node tools/duels/draft-setups.mjs ascent
node tools/duels/draft-setups.mjs --all [--verbose]
node tools/duels/validate-setups.mjs [map ...]
node tools/duels/flag-scenes.mjs --scenes ascent.json --flags duel-flags.jsonl
```

`flag-scenes.mjs` appends the game server's scene flags to the matching website
scene `notes` so the Duel editor can review them. It skips duplicate notes and
leaves every spawn and side field untouched. `--out` writes an aside file and
`--since` ignores older flags. Tests: `node --test tools/duels/flag-scenes.test.mjs`.

The game server also queues each accepted flag in `duel-flag-outbox`. Run
`node tools/duels/forward-flags.mjs` with `AIMVAL_FLAG_OUTBOX` set to that
directory, `AIMVAL_FLAG_ENDPOINT` set to the dashboard's authenticated
`/internal/duels/` endpoint through the service's loopback connection, and
`AIMVAL_FLAG_KEY_FILE` set to the dashboard service key file. The forwarder
checks every five seconds and removes a flag only after the website accepts
its stable ID. `--once` runs one check for a local fixture or a service timer.
The client confirms when the server has queued the flag.
The dashboard's loopback flag route uses `DASHBOARD_DUEL_FLAGS=1`.

### Hosted forwarding

The live game writes to `duel-flag-outbox` in its Pelican volume. On the game host,
install `forward-flags.mjs` and `hosted/send.mjs` under `/opt/aimval-flag-forward`,
set the absolute queue path in `/etc/aimval-flag-forward/outbox.env`, and enable
`aimval-flag-forward.timer`. Its SSH config at `/etc/aimval-flag-forward/ssh_config`
uses a dedicated identity and pins the dashboard host key under `aimval-dashboard`.

On the dashboard host, install `hosted/receive.mjs` at
`/opt/aimval-flag-relay/receive.mjs`. Restrict the forwarding public key to the
forced command `sudo -n -u bambooz-dashboard /usr/bin/node /opt/aimval-flag-relay/receive.mjs`
with OpenSSH's `restrict` option. The relay calls HQ over loopback, using the
ingest key on the dashboard host. Enable `DASHBOARD_DUEL_FLAGS=1` in a service
drop-in so a dashboard redeploy preserves it.

After a game or dashboard deployment, check that the timer is active, its outbox
points at the running game's volume, and the running dashboard has flag delivery
enabled. Check `journalctl -u aimval-flag-forward.service` for delivery and pending
counts. The queue removes a flag only after HQ acknowledges it.

`AIMVAL_UPSTREAM` points at the upstream clone (default `<repo>/.upstream/open-aim`).

## Coordinates

Map collision is read from `app/site/aim-maps/<id>.collision.json` or, for Abyss,
`base/aim-maps/infinity.collision.json`. Every instance matrix already converts local
vertices to studio meters, so the tools apply the matrix and nothing else. `walkSets`
selects the walkable triangle set (usually `pawn`).

`verify-coordinates.mjs` checks the conversion against recorded grounded trace feet
(`traces/ascent-*.jsonl`) and against every drill player spawn and spawner position. On
2026-12-02 the worst trace delta was 0.033 m (capsule radius on a slope) and 94 percent of
drill player spawns landed on the map floor within 0.35 m. The rest sit on authored drill
geometry or props that are not in the map collision set.

## Draft rules

Each setup must pass all of these, both here and again in `validate-setups.mjs`:

- Both spawn areas sit on walkable floor (upward normal at least cos 44.765 degrees), are
  inside the map, stand clear of walls by the 0.42 m capsule radius, and have 1.75 m of
  headroom (eye height from `docs/TRACES.md`).
- No point of one spawn area sees any point of the other at eye height.
- The area centers are 8 to 45 m apart.
- Each side has a reachable spot within about 5 m that sees the other area. Reachability
  is a clear straight walk line at waist height with floor probes at each quarter, not a
  full path search.
- Areas are 0.3 to 0.9 m squares, shrunk until every 3x3 sample point passes.

The draft tool samples walkable points every 2.5 m, names each by its nearest minimap
callout, and spreads anchors over each callout region. It keeps 8 to 16 setups per map,
prefers drill spawns and authored pre-aim spots, and ranks candidates by fight distance
and peek distance. Setups are spread by midpoint separation (14 m first, relaxed only when
a map cannot fill the target) and by at most two uses of the same callout (four on maps
with ten or fewer callouts).

`reason` on each setup names the attacker and defender callout ids, the drill file and
spawner or player spawn when one was used, the distance, the blocked spawn lines and the
peek distances. Maps or sides with no drill source say so. Pearl has only seven upstream
callouts, so its names are generic (`A-site`, `Mid`) and it accepts the minimum of eight
setups.

## Duel bot ranks

`data/duels/bot-ranks.json` is starting data for the duel bot, Iron to Radiant, monotonic
from loose to tight. `validate-setups.mjs` checks all fields exist and stay monotonic. The
values are seeds for tuning, not measured player data.
