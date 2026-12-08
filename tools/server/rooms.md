# Lobby room API

Enable rooms by provisioning `AIMVAL_LOBBY_SECRET` on the game server and lobby.
Generate at least 32 random bytes and encode them as hex for the environment.
The server uses the exact UTF-8 bytes of that value as the HMAC key. Provision it
through the hosts' private runtime configuration. Without a configured secret
the game socket still answers status queries.

For Pelican with a single public UDP allocation, set `"adminOnGamePort": true`
in `aimval-server.json` beside the executable. The game socket then handles the
authenticated admin exchange and the separate admin socket is disabled. Point
the lobby's admin requests to the same UDP port as players.

To use a file on the game server, set `"lobbySecretFile": "lobby-secret"` in
`aimval-server.json`. Put the secret in that file in the server's working
folder with private runtime permissions and keep it out of Git. The file takes
precedence over the environment variable and may end in one LF or CRLF.

The administrative UDP socket defaults to `127.0.0.1:7001`. Set
`AIMVAL_ADMIN_BIND` to the game server's private IPv4 address and
`AIMVAL_ADMIN_PORT` to its admin allocation when the lobby runs on another host.
With a container that needs to bind all interfaces, use `0.0.0.0` and forward the
admin allocation only on the private link. Allow UDP from the lobby host to the
admin address and port. The admin socket always requires HMAC authentication.

On the lobby host, import `createRoom` and `issueRoomToken` from
`tools/server/rooms.mjs`, or run the built-in Node lobby:

- Install the checkout under `/opt/aimval` and use Node 22 or newer.
- Set `AIMVAL_LOBBY_SECRET`, `AIMVAL_GAME_ADDRESS`, `AIMVAL_GAME_PORT` and
  `PORT` in `/etc/aimval/lobby.env` with root-only permissions. The default
  ports are 7000 for the game and 7410 for HTTP. Set `AIMVAL_ADMIN_HOST`
  and `AIMVAL_ADMIN_PORT` if using a separate admin endpoint.
- Use the systemd unit and nested nginx location in `services/lobby/deploy/`.
  The lobby listens only on IPv4 loopback. nginx checks `X-AimVal-Key` and
  overwrites `X-Real-IP` before proxying.
- Under `/aimval/lobby/`, send `POST rooms` with `{map, mode}` to receive
  `{code}`, then send `POST join` with `{code}` to receive
  `{address, port, token, map, mode, weapon}`. `GET health` reports
  `{ok, lobbyApiVersion, gameUdpVersion, adminProtocolVersion}`. The lobby
  reads the game server's UDP status at its advertised endpoint. A missing
  wire version or an admin version the lobby cannot speak is reported as
  `null`. An unreachable game server returns HTTP 503. Version-aware clients
  check health before downloading game assets or requesting a token.
  This covers online and hosted solo Duels and PvP rooms. Drills and local
  Creator previews have no lobby connection.
- Codes live in memory. The lobby polls authenticated game session status and
  checks it before issuing a token. A staged Duel code stays active through
  scene changes and the result screen until the game server closes the session.
- The Windows client stages two-player Duels through `POST /aimval/lobby/party`.
  Hosting reserves a seat and returns a match code. The Servers screen lists
  parties with one open seat, and either that screen or the code can join one.
  The service creates the UDP room when both seats are ready. The client then
  sends the same seat ticket to `POST join` for a fresh 30-second credential
  on each connection. The game server gives the same slot back after a
  disconnect, even from a new IP or port. It waits up to 60 seconds after
  detecting a drop before closing the session. Rejoining restarts the scene.
  A player can leave through either UDP or the party route. Both tickets can
  poll for their own final wins, losses and draws for up to 60 seconds after
  the lobby observes closure. The first remaining ticket becomes host when
  the host leaves or expires before launch. PvP and hosted Solo Duels still
  use the direct room flow. Local drills, Creator play and Duel previews have
  no online session or ticket.
- The party route is lobby API version 2. `list` rows carry `map`, the map's
  `name`, its cover `image` path, `weapon` and `count`. Map ids accept the
  shipped id or display name, so `bind` resolves to `duality` and `haven` to
  `triad`. `host` accepts `map`, `weapon`, `scenes`, `freezeSeconds`,
  `timeLimitSeconds` and `bot`. `random` maps and `random-early`, `random-mid`
  and `random-end` weapons resolve once when the room starts.
- Host settings change through `POST party {op:"settings", code, ticket,
  revision, ...}`. The host can change `map`, `weapon`, `scenes`,
  `freezeSeconds`, `timeLimitSeconds` and `bot`. An accepted change or kick
  increments the lobby `revision` and clears both ready flags. `POST party
  {op:"kick", code, ticket, revision, seat}` removes the other seat. A stale `revision` on
  `update` (ready), `settings` or `kick` returns HTTP 409. A missing revision
  stays accepted for older clients. An `aimval://join/<code>` invite link works
  anywhere a room code does. The party entry and its settings stay in memory
  after the session closes so Rematch can ready the same code. The game server
  does not yet apply the freeze and time limit overrides; the lobby passes them
  with the room request for the server work that follows.

The underlying UDP helpers can also be used directly:

```js
const secret = process.env.AIMVAL_LOBBY_SECRET;
const room = await createRoom({ host: gamePrivateIp, port: 7001, secret, map, mode });
// Save room under the new join code. On each join, issue a separate token.
const token = issueRoomToken({ secret, room });
// Return token and the public game endpoint over the lobby's HTTPS connection.
```

A room holds two peers. Each token is single-use, expires in 30 seconds by
default and carries a signed room ID, nonce and UTC expiration. Keep the lobby
and game clocks synchronized. The game closes empty rooms after 60 seconds and
times out inactive peers after five seconds of server ticks. Use the
`maxRooms` JSON setting for the game server's room limit.

Admin creation first obtains a stateless cookie bound to the source IPv4 address,
UDP port and request nonce. The signed create request includes the cookie, map,
mode and two little-endian 32-bit timing fields. Freeze and fight limits are
128 Hz tick counts. The value `0xffffffff` selects the authored scene timing.
Retries for the same nonce within the cookie lifetime return the same
room ID. Cookies expire within eight seconds and a restart invalidates them.
Keep both halves of the exchange on one UDP socket. For staged Duels the
request registers two derived seat keys in host and guest order. Each
credential has its own nonce and is redeemed at most once, including when
multiple credentials are requested in the same second.

The AV3 `roomSessionStatus` helper returns
`{ active, mapGeneration, seats, sceneCount, reservationTicks }`
with `{ wins, losses, draws }` in registered seat order. Map generation starts
at 1 after the first load and advances on each map load. Scene changes on the
same map keep the current generation. The counters describe completed scenes
only, and are accumulated by the game server. `endRoomSession` returns the
same report after ending play. `reservationTicks` is null while no admission
deadline applies. `roomSessionScene` reads an indexed record for the lobby's
authenticated session results path. Update the game server and lobby together.

`loadRoomMap({ host, port, secret, room, map })` queues a Duel map change at the
next scene boundary. The client stages its collision and render assets and
acknowledges that load ID. Both seats must acknowledge within 90 seconds and the
server must have the new map and its scenes before the generation advances. A
failed load resumes the previous map.

Game packets use raw UDP with authenticated headers and a source-bound handshake.
The wire format has no encryption or protection against a party that observes
the entire game handshake. Use matching AV12 server and netbot builds. The lobby
admin protocol is AV3.

## Duel scene feed

Set `duelSceneUrl` in `aimval-server.json` to the website's HTTPS export
directory. Each `<map>.json` contains `map`, an increasing positive integer
`revision`, and `setups` with stable `id`, `sides`, `freezeSeconds` and
`timeLimit`. The server uses the room weapon for both sides. Approval and
source fields do not affect play.

The server fetches the feed when it loads a map and checks loaded maps for
updates in the background. The save handler can call
`refreshDuelScenes({ host, port, secret, map })` to trigger a refresh for
an already loaded map. A newer list with playable scenes replaces the cached
copy in `data/duels/<map>.cache.json`. An unavailable feed, stale revision or
empty valid list keeps the last usable copy. Active scenes keep their original
spawn data and ID until the next draw, including during results and flags.

## Map collision

Set `"collisionPath": "assets-local/server-maps"` in `aimval-server.json` to
choose the map file directory. Relative paths are relative to the server's
working folder. The default is `assets-local/server-maps`. The server needs
write access there, `curl` on PATH, and HTTPS access to
`raw.githubusercontent.com` to fetch uncached files on demand. It downloads
only the requested map's collision sidecar, GLB, optional surface and rope
sidecars, and two upstream spawn scenarios. The manifest pins byte counts and
SHA-256 hashes to `upstream.lock.json`. The server checks staged downloads
before renaming them into place and checks the files again before parsing.

For development, set `AIMVAL_UPSTREAM` to a pinned openVaim checkout and omit
`collisionPath`. This uses the checkout as a read-only source. Netbots use
the same environment variable, with `.upstream/open-aim` as their fallback.
Set `AIMVAL_MAP` on the bot only when testing a map other than Ascent.

Rooms on the same map share the collision tree. With `maxLoadedMaps` at the
default of 6, another map evicts an idle cached map once space is needed. Increase the limit
only after measuring the peak on the target host with multiple maps. One Ascent
room peaks near 560 MB, so the live Pelican server (588 MB limit) sets
`"maxLoadedMaps": 1`; with the default it was OOM-killed on the second map. The
loader serializes new map loads on a background thread. Allow for first-use
latency when configuring a reverse proxy for room creation.

Movement rooms use two pinned drill spawn poses on Ascent. Use mode
`duels` for the scored round flow described below.

## Duels

Create a room with `POST rooms {"map":"ascent","mode":"duels"}`. Optionally set
`"weapon":"ghost"` for a room loadout from `data/rulesets/duels.json`. Add
`"bot":"immortal"` for a solo room. The server reserves the second slot and
joins its bot through the same authenticated client protocol after the first
player connects.

Run the server from a working directory containing `data/rulesets/` and
`data/duels/`. A Duel map needs an approved `data/duels/<map>.json`. With
`--dev-duel-drafts`, the server can fall back to `<map>.draft.json` when the
approved file is absent. Setup edits take effect after the cached map reloads.
The server appends results to `duel-history.jsonl` in its working directory.
Each entry records the room, map, setup ID, score, damage in hundredths of a
point, and fight and reaction times in 128 Hz ticks. Reaction value 4294967295
means the first shot had no preceding sight event.

From the same data directory, run `aimval_bot --join CODE --rank radiant
--seed 42`. It needs curl on PATH and reads the profiles in
`data/duels/bot-ranks.json`. Override the lobby base with `AIMVAL_LOBBY_URL`.
For an authenticated lobby, point `AIMVAL_LOBBY_HEADER_FILE` at a private
curl header file containing the required `X-AimVal-Key` header.

`node tools/server/smoke-duel.mjs build/release` runs short PvP and solo
sessions on Ascent. It prints the results, mean wall time and CPU per room
tick, process peak RSS, and per-room object storage. The object totals
exclude shared map and rules data, allocator overhead and heap allocations
owned by the client.

On Windows with the map packs installed, run the game guard and then
`node tools/server/smoke-duel.mjs build/dev --client-only` to check a Windows PvP join,
a solo Ghost Duel and a local Creator preview on monitor 2 with capture off.
For a repository build against the live lobby, point `AIMVAL_LOBBY_KEY_FILE` at the
private access key file. Installed clients read their launcher's access key.

## Netbot

Set `AIMVAL_ROOM_TOKEN` to a fresh token for each process. Run
`aimval_netbot --join HOST PORT 0` and `aimval_netbot --join HOST PORT 1` for
the two movement scripts. The bot prints its decoded snapshot count and final
positions, then leaves.

Run `aimval_netbot --simulate build/validation/f1-net.json` for the deterministic
two-client simulator with 2% packet loss. Ascent prediction uses the same
128 Hz movement and collision as the server. The simulator checks identical
prediction, a deliberate offset, and 1-ULP client drift at 0, 40, 80 and 150 ms
one-way latency. The isolated rewind hit/miss cases use those
latencies as round-trip times. A separate 150 ms one-way case exceeds the
250 ms rewind window once both network legs and input buffering are included.
The server traces single rays against rewound player bounds. Shots include
the two snapshots used to display the target, so
the server can reproduce the client's interpolation across a dropped snapshot.
From the repository root, run `node tools/server/smoke-net.mjs build/dev` to
check status, two rooms sharing Ascent collision, and both bot routes on loopback.
Use `build/release` for timing. The smoke script enables `--profile-room-ticks`,
which prints room-step wall time, thread CPU counters and peak RSS at shutdown.
Windows reports thread CPU cycles. Linux reports thread CPU time.
Run `node tools/server/smoke-lobby.mjs build/dev` to exercise the HTTP lobby,
the game-port admin path and the secret file. The test waits for the real
60-second empty-room timeout and confirms the code returns HTTP 404.
Run `node --test "services/lobby/test/*.test.js"` for the HTTP service tests.
