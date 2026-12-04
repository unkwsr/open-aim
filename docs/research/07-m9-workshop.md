# M9.3 Community Workshop research

## Summary

Upstream's client code exposes public catalog and scene GET requests without a bearer token. Source inspection supports a read-only external client design. The 2026-12-03 22:16 UTC quota block had cleared by the 2026-12-04 00:01:53 UTC retest: health, catalog and one scene returned 200 `application/json`, with no CORS header. The paths stay undocumented with no published terms, and the legacy prod-api path returns 404, so whether to build a read client is Ryan's decision.
PLAN.md requires stopping and asking Ryan if upstream refuses. The retest did not refuse, but it also did not establish permission, so a read client is not approved.
Upstream publish, likes, moderation and scores use a separate authenticated service at `aimtrainer-workshop.aimtw-hub.workers.dev`.
AimVal already has a lobby at `https://bambooz.dev/aimval/lobby/` and a headless game server. Workshop should be a separate HTTPS service on `minecraft-server`, proxied by nginx, with SQLite and Discord OAuth.
Implement in phases: public upstream browse/play, then AimVal publish and likes, then per-drill leaderboards.

## Upstream sources

| file | line or beautified range | what it proves |
|---|---:|---|
| `docs/PLAN.md` | 133-145, especially 137 | M9.3 two-way scope, stop-and-ask condition, Discord OAuth and three local features. |
| `docs/parity/parity.json` | 83 | Existing parity row `workshop`, todo, `M9.3`, upstream source files and Ryan's split-service decision. |
| `.upstream/open-aim/app/main.js` | 240-254 | Public API paths, online API hostname, local override, Discord client id and localhost OAuth callback. |
| `.upstream/open-aim/app/main.js` | 260-301 | Bearer token handling is optional per call; authorized requests require saved session. JSON request helper has 12 second timeout. |
| `.upstream/open-aim/app/main.js` | 363-401 | Public catalog retrieval: `/v1/workshop?page=N`, page loop up to 50 with 100 entries/page; missing `facts` triggers `/v1/scenes/<shareCode>`. |
| `.upstream/open-aim/app/main.js` | 581-610 | Local server accepts only GET, HEAD, or one catalog lookup POST and checks Host to prevent DNS rebinding. This is the offline helper, not the upstream cloud API. |
| `.upstream/open-aim/app/main.js` | 1080-1105 | Discord OAuth uses `identify`, state and PKCE S256; token stored against API base; `/v1/me` is authenticated. |
| `.upstream/open-aim/app/main.js` | 1181-1199 | Like-state GET and score GET are public-or-authorized calls; score submission is authenticated POST. |
| `.upstream/open-aim/app/preload.js` | 84-108 | Renderer bridge actions for login, likes, scores, publish, owner tools and moderation. |
| `.upstream/open-aim/app/community-workshop.js` | 156-195 | UI-disclosed moderation flow and advertised limits: 10 uploads/day, Discord account age 7 days, drill max 100 KB; moderator plays upload before approval. |
| `.upstream/open-aim/app/community-workshop.js` | 234-244 | Share codes are 16 hex chars; search uses `GET /prod-api/api/v1/public/val/aimlab/pw/items?pageNum=1&pageSize=100&sort=LATEST`. |
| `.upstream/open-aim/app/community-workshop.js` | 1301-1419 | Leaderboard shows top 5 and account best; qualifying result requires no pre-aim aids, pause or mid-round settings change. |
| `.upstream/open-aim/app/community-feed.js` | 1-87 | Feed adapts workshop item/scene to card schema, sorts, filters, caps page size at 100. It is local feed shaping, not cloud API implementation. |
| `docs/CONTENT_FORMATS.md` | `Drills: scenarios/*.json` and Creator output | AimVal-compatible community bundle: `{item, scene}`, scene doc schemaVersion 2 and 16-hex share code. |
| `docs/HANDOFF.md` | Lobby and Distribution bullets | Live lobby path, service host and existing nginx include locations. |
| `docs/SERVER_HOSTING.md` | Build, Deploy and F1 netcode sections | Pelican game server is UDP-only; web API belongs on web host, not game allocation. |

## Values and formats

### Upstream read contract

- Service base URL in packaged client: `https://aimtrainer-workshop.aimtw-hub.workers.dev` (`app/main.js:247-250`). A source run can override `AIM_WORKSHOP_API`; development default is localhost:8138.
- Public catalog: `GET /v1/workshop?page=<1-based page>` (`app/main.js:387-401`). Code fetches sequential pages, stops on non-array or fewer than 100 items, and tries up to 50 pages. No Authorization header is passed by `workshopRead` (`363-371`).
- Public detail: `GET /v1/scenes/<16-hex shareCode>` when catalog item lacks `facts` (`398-400`).
- Feed-shaped legacy endpoint in the renderer: `GET /prod-api/api/v1/public/val/aimlab/pw/items` with `pageNum`, `pageSize`, `sort` (`community-workshop.js:240-243`). The deployed service may be fronted/re-written by upstream; source does not identify its host from this path alone.
- Share codes are 16 hex chars. UI displays first six uppercase chars; lookup strips non-hex and accepts prefixes of at least four (`community-workshop.js:234-244`). Collision handling lists up to six matches (`327-337`).
- Drill bundle from `CONTENT_FORMATS.md`: `{ item, scene }`; item carries name, description, type, mapId, shareCode, sceneKey, status, counts and times. Scene includes author identity and `doc`. `doc` may be object or JSON string. Current doc schema version is 2.
- Public service source/code evidence confirms reads are designed without login. It does not prove live CORS `Access-Control-Allow-Origin`, origin allowlisting, actual rate limits, uptime, or the terms under which a third-party client may download and play user content.

### Upstream write and identity contract

- OAuth: `GET /v1/health`, then Discord authorization with `scope=identify`, `state`, `code_challenge_method=S256`; redirect is `http://127.0.0.1:<port>/api/local/workshop/oauth/callback` (`main.js:1080-1095`). Exchange posts to `/v1/auth/discord/exchange` (`main.js:352`); code requires auth-gated health mode (`1081-1084`).
- Session: `{api, token, user}` persisted in `workshop-session.json`; only reused for the same configured API base (`260-266`). Bearer authorization is sent only where `authorized` is true (`274-283`).
- Workshop likes and boards: `/v1/workshop/<code>/like`, `/scores`; score submission POST uses numeric `score`, `seconds`, `accuracy`, integer `killed`, `total` (`1182-1199`). User-visible board is top five and the signed-in user's best; scores are per Discord account (`community-workshop.js:1301-1304`).
- Publish/moderation: preload exposes `publish`, `pending`, `moderate`, `published`, settings and ban controls (`preload.js:92-104`). UI says uploads enter a moderator-played queue, approved items go public, moderators can remove later (`community-workshop.js:177-182`).
- Displayed upstream limits: max 10 uploads per day, account age at least 7 days, drill at most 100 KB. These are UI copy; enforcement is not verified because the service implementation is not in this checkout.
- UI supports creator rename, cover, delete, hide and moderator cover/hide/delete. Cover upload is capped in client at about 200 KB and accepted MIME list JPEG/PNG/WebP for moderator path; owner path checks JPEG despite generic UI text (`main.js:1200-1224`). Treat server-side enforcement as authoritative.
- Terms and acceptable-use terms were not found in the inspected source. Need Ryan's decision on terms before storing third-party uploads or reproducing upstream content outside local play.

### Outside-client feasibility verdict

Source-level verdict: feasible for anonymous read-only access. Public catalog and scene paths are called with plain GET and no auth, and an external Windows client can issue ordinary HTTPS requests. There is no source evidence of an origin check for these routes because the client is a desktop process and does not send an Origin header (`main.js:363-371`, `387-401`).

Runtime status on 2026-12-04 00:01:53 UTC: reachable. Plain GETs returned `/v1/health` 200
`application/json` `{"ok":true,"mode":"auth-gated"}`, `/v1/workshop?page=1` 200
`application/json` 56778 bytes with `Cache-Control: public, max-age=30`, and
`/v1/scenes/917bd0f85b908064` 200 4890 bytes. The legacy
`/prod-api/api/v1/public/val/aimlab/pw/items` path on the same host returned 404
`{"error":"Not found."}`. No response carried Retry-After or a CORS header. The 1027 daily
quota response is gone, so an anonymous read client is technically viable, but the path is
undocumented, has no published terms and shares a quota that ran out by 22:16 UTC the day
before. Whether to build it is Ryan's decision. This record does not approve it.

Next action: Ryan decides whether AimVal may depend on an undocumented upstream path. If he
approves, keep the client polite: sequential paging, cache by code and content hash,
conditional requests if supported, no bulk scraping, no upstream likes or scores, and a clear
backoff path when the shared quota returns 1027. If he does not, stop the upstream read half
of M9.3.

## Current AimVal state

- M9.3 is a single `todo` parity row and there is no Workshop service or client implementation in the plan-completed state (`docs/parity/parity.json:83`).
- Existing Windows Creator saves `{item, drill}` drafts under `%APPDATA%/AimVal/creator`; export/import support can provide the draft-to-scene conversion baseline (`docs/HANDOFF.md`, Creator section; `docs/CONTENT_FORMATS.md`, Creator output).
- `game/services/workshop` is the planned module name, not an implemented module (`docs/parity/parity.json:19,83`).
- Lobby runs at `https://bambooz.dev/aimval/lobby/` on the existing `aimval-lobby` service (`docs/HANDOFF.md`, Lobby bullet). Existing nginx config files are `snippets/bambooz-aimval.conf` and `conf.d/aimval-map.conf` (`docs/HANDOFF.md`, Distribution bullet).
- AimVal game server is UDP 7000 on Pelican node 5 and has no HTTP API role (`docs/SERVER_HOSTING.md`, F1 netcode). Existing node has systemd web services on `minecraft-server` and nginx fronts `bambooz.dev` (`projects/infrastructure/nodes-and-web-estate.md`, Web estate).
- Discord OAuth client registration/credentials for AimVal Workshop do not exist in repo evidence. Do not reuse upstream's client ID or secret.
- Current drill reader supports scene doc v2; workshop download must validate through the same parser/importer instead of inventing a separate runtime scene path (`docs/CONTENT_FORMATS.md`, Drills; `docs/HANDOFF.md`, Creator import/export).

## Implementation plan for a smaller model

### Phase 1: upstream browse and play, read-only

1. Resolve the upstream decision above. The 2026-12-04 probe cleared availability but not
   permission: the path is undocumented and has no terms, so wait for Ryan's call. Do not
   silently substitute a scraper or mirror.
2. Add a `game/services/workshop` client around an injectable HTTPS transport: `listUpstream(page, sort/filter)`, `getUpstreamScene(code)`, `listAimVal(...)`, `getAimValScene(code)`. Keep base URLs in config, not hard-coded into UI.
3. Add response-size, timeout, pagination and schema limits. Cache downloaded scenes under `%APPDATA%/AimVal/workshop/upstream/<code>.json`, with source URL, retrieval timestamp and SHA-256 metadata. Cache is disposable and never treated as trusted input.
4. Convert upstream `{item,scene}` to the existing Creator/import model. Validate 16-hex code, valid JSON, map id, `doc.schemaVersion == 2`, counts/ranges and max decoded size. Surface unsupported drills with a clear error; never execute scripts or arbitrary URLs from bundle fields.
5. Add browse and detail UI to Creator/Community screen, then Play using the existing `scene_doc` runtime. Initially there are no likes or scores against upstream.
6. Trace/fixture evidence: sanitized real public catalog and detail fixtures with attribution and captured response metadata; compare normalized imported scene to `aimval_drills` output and run a headless scripted round. Do not include Riot-derived assets or unlicensed cover images in Git.

### Phase 2: AimVal publish and likes

1. Deploy service on `minecraft-server`, adjacent to the current lobby process and under a separate systemd unit/user. Bind only `127.0.0.1:<unused-port>`; expose `https://bambooz.dev/aimval/workshop/api/` through nginx TLS. Do not run inside Pelican's UDP allocation.
2. Keep browser OAuth callback on the public web host, using a new Discord OAuth app with `identify`. Use one-time state, PKCE where Discord flow supports it, exact redirect URI, short-lived exchange code, and server-side exchange. The Windows app opens system browser and receives a loopback callback on a random local port, then redeems the code over TLS.
3. Issue opaque random session tokens; store only token hashes, expiry, Discord user id and display snapshot. Keep OAuth client secret in service environment file mode 0600, never in executable or repo. Logout revokes session. No client-side role claims.
4. Minimal SQLite tables: `users(discord_id PK, display_name, created_at, banned_at)`, `sessions(token_hash PK, user_id, expires_at)`, `drills(id PK, share_code UNIQUE, owner_id, title, description, map_id, doc_json, doc_sha256, status, created_at, updated_at, moderator_id, moderation_note)`, `likes(user_id, drill_id, created_at, UNIQUE(user_id,drill_id))`. Index public status/date, owner, likes counts.
5. Publish validates 16-hex generated code, title length, plain-text description length, map allowlist, schema v2, no unexpected large strings/arrays, total decompressed JSON max 100 KB (initial cap matched upstream UI), and rate quotas (start at 10/day/account, with anti-abuse per-IP cap). Validate then store canonical JSON transactionally. Do not accept arbitrary cover uploads in first release.
6. New drills start `pending`; private preview available only to author and moderator. Moderator checks queue, plays in isolated validation mode, then approves/rejects with reason. Hide/unhide, delete and ban actions are audited with actor and timestamp. Public APIs return only `approved` drills.
7. Likes require login, are idempotent toggle/PUT and unique per user/drill. Public catalog/detail and like counts are anonymous reads. No client may set counts directly.
8. Use per-route and per-IP throttles, HTTPS only, request body cap at reverse proxy and app, restrictive CORS only for owned lobby origin if web UI needs it (native client does not rely on CORS), and CSRF defense on cookie-auth browser endpoints. Prefer Authorization bearer for native API and avoid auth cookies in the game process.

### Phase 3: leaderboards

1. Add `scores(id, drill_id, user_id, score, seconds, accuracy, killed, total, rules_hash, created_at)` plus unique best record or transactional upsert to one best score per user/drill. Leaderboard reads return top five and caller's own position.
2. Client only submits after local eligibility checks: no pause, no pre-aim aids, no settings changes. Server validates types, finite values, range caps and that drill is public; eligibility cannot be trusted solely because the client says so. Add signed run evidence or replay validation later if cheating becomes material.
3. Sort by score descending and deterministic tie-breaks (seconds, timestamp, user id); expose only display name and score fields. Add report/moderation workflow for abusive names.
4. Include database migration, ranking query tests, duplicate/idempotency tests and manual score tampering test before enabling public boards.

### Hosting, retention and operations

- Service code should live in a dedicated AimVal `services/workshop` directory or repo if deployment separation becomes useful. Run non-root service account and systemd hardening (`NoNewPrivileges`, private tmp, writable data dir only). Restrict port to loopback; nginx is sole public ingress.
- Keep SQLite and uploaded scene JSON outside web root, mode 0700/0600, with WAL and transactional writes. Initial backup cadence: daily SQLite online backup, retain 14 daily and 8 weekly snapshots, plus one pre-migration snapshot. Store under `/home/ubuntu/backups/aimval-workshop/`, checksum manifest, and copy encrypted backup to mysql-server if storage permits. Test restore quarterly.
- Retention: keep pending submissions 30 days, rejected metadata 90 days then delete payload, approved drills until owner deletes/moderator removes, audit log 1 year, revoked/expired sessions purge daily. Publish a deletion and appeal route before opening uploads.
- Monitor health, DB size, disk headroom, OAuth failures, rate-limit rejections and queue age. Never log OAuth codes, bearer tokens, full user IP long-term, or complete private pending drill bodies.
- Add service status to existing operations checks, and document deploy/rollback beside `docs/SERVER_HOSTING.md`. Keep this HTTP service independent from Pelican lifecycle/restarts.

## Tests and evidence

| phase | trace or fixture | command/check | acceptance |
|---|---|---|---|
| upstream gate | live health/catalog + one public scene, bounded and saved outside Git if license permits | single `curl.exe`/PowerShell HTTPS GET per endpoint; no retry loop | 2xx JSON, no auth, reasonable size, no block; terms permit read/play. Otherwise stop and ask Ryan. |
| import | sanitized `{item,scene}` fixture for doc v2, malformed JSON, oversized JSON, unknown map/version | existing `aimval_tests` scene-doc cases plus new workshop client/parser tests | valid fixture loads and plays; malformed/oversized rejected before allocation. |
| API publish | draft with max and over-limit payloads, invalid codes, unauthorized request, duplicate publish | service unit tests and loopback HTTP smoke | only authenticated owner can submit; invalid data rejected; no pending item in public list. |
| moderation/likes | pending-to-approved/rejected, hide/unhide, repeat like toggles, other-owner edit | service integration checks with temporary SQLite DB | only approved visible; each account has one like; actions audited. |
| leaderboard | fabricated non-finite, negative, huge, duplicate and ineligible score submits | service API tests plus client round trace | invalid scores rejected; top five and own best stable and deterministic. |
| deploy | nginx path, TLS, OAuth callback and loopback API | nginx config test, systemd health, external GET, Discord sign-in | only intended prefix public; service inaccessible directly; secrets not in logs; restore drill tested. |

Commands should be added to repo tooling after implementation; no tests or builds were run during this read-only research task.

## Risks and open questions

- Does the live upstream worker permit downloads and third-party clients under its terms? Must be checked before code; source inspection cannot answer contractual terms or current server behavior.
- The Cloudflare Worker daily request quota can return HTTP 429 with `error code: 1027` for every client. It did at 22:16 UTC on 2026-12-03 and had cleared by the 00:01:53 UTC retest on 2026-12-04. Any client must surface that body and back off instead of treating it as an empty refusal.
- Are exact routes still live, and does the worker send CORS headers or reject Origin? Desktop calls do not require CORS, but an implementation using browser UI would.
- Service implementation `workshop/worker.mjs` cited by UI is absent in this clone, so advertised limits and moderation behavior have no server-side source proof.
- Upstream content is user-generated. Terms may prohibit redistribution, persistent caching, branding, or showing creator identity outside their app. Cache minimally and display attribution pending review.
- Creator share codes and local codes could collide. Keep upstream and AimVal namespaces/source labels separate and never submit an upstream drill to AimVal unless explicitly republished by the user.
- Score claims are forgeable by an untrusted client. Initial boards can be casual; competitive integrity requires server-replay verification or deterministic proof.
- OAuth desktop callback ownership, Discord OAuth app setup, user name changes, deletion requests, moderation staffing and acceptable-use policy need decisions before public launch.
- Hosting capacity/backup destination and database ownership need confirmation. Do not add load to the Pelican game allocation or reuse its secret file.

## Parity rows to update

- Keep `workshop` row at `M9.3`, module `game/services/workshop`, upstream `app/community-workshop.js` and `app/community-feed.js` (`docs/parity/parity.json:19,83`).
- Phase 1 acceptance: mark row `in-progress`, notes identify upstream browse/play as read-only and include the successful endpoint check evidence. Preserve explicit stop condition if blocked.
- Phase 2 acceptance: note AimVal publish, share codes, Discord identity, moderation and likes on VPS; upstream-read path remains separate.
- Phase 3 acceptance: note leaderboard scoring, per-account best, eligibility policy and validation evidence. Mark `done` only after all three phases pass and any remaining upstream parity is documented.
- Current verdict: implementation feasible from code architecture and the live read paths work, but permission to depend on them is still an open decision for Ryan.
