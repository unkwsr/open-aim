# AimVal Workshop service

Community drills for AimVal on the VPS. This service owns AimVal publishing, likes and
leaderboards with Discord sign in. Upstream openVaim read access is a separate concern and
is currently blocked, see the handoff.

## Contract

All responses are JSON under `https://bambooz.dev/aimval/workshop/`.

- `GET /v1/health` public status, never includes secrets.
- `GET /v1/auth/discord/url?state=&challenge=` public PKCE authorize URL for the desktop client.
- `POST /v1/auth/discord/exchange` `{code, verifier}` returns an opaque session token.
- `POST /v1/auth/logout` with `Authorization: Bearer <token>`.
- `GET /v1/workshop?page=1` approved drills, 50 per page.
- `GET /v1/scenes/<16 hex>` `{item, scene}` for an approved drill.
- `POST /v1/workshop` publish `{title, description, mapId, doc, shareCode?}`. New drills are
  `pending` until a moderator approves them. Ten uploads per account per day.
- `GET /v1/workshop/<code>/like` public count; `PUT` and `DELETE` toggle one like per account.
- `GET /v1/workshop/<code>/scores` top five plus the caller's best;
  `POST` submits `{score, seconds, accuracy, killed, total}` and keeps the best per account.
- `POST /v1/moderation/<code>` `{status, note}` with `X-Workshop-Admin` approves, rejects or
  hides a drill.

The service binds `127.0.0.1` only. nginx is the sole public ingress. Scores are validated
for type and range; the client still applies the local eligibility rules, and replay
verification is future work.

## Configuration

Secrets live in `/etc/aimval/workshop.env` (root:www-data 0640), never in Git:

```
PORT=7411
WORKSHOP_DB=/srv/aimval-workshop/workshop.db
DISCORD_CLIENT_ID=
DISCORD_CLIENT_SECRET=
DISCORD_REDIRECT_URI=http://127.0.0.1:7420/api/local/workshop/oauth/callback
WORKSHOP_ADMIN_TOKEN=
WORKSHOP_MAPS=
```

`WORKSHOP_MAPS` is optional and falls back to the ids in `data/maps.json`. Discord sign in
stays disabled until a new AimVal Workshop Discord application exists and its id, secret and
exact redirect URI are set. Do not reuse upstream openVaim's Discord application.

## Deploy

1. Copy the repo to `/opt/aimval` and create `/srv/aimval-workshop` owned by www-data (0700).
2. Install `deploy/aimval-workshop.service` in `/etc/systemd/system`, `daemon-reload`, enable
   and start it.
3. Add `include /etc/nginx/snippets/aimval-workshop.conf;` inside the bambooz.dev TLS block,
   run `nginx -t`, then reload nginx.
4. Verify `curl -s https://bambooz.dev/aimval/workshop/v1/health` and one loopback request.
5. Back up the SQLite database daily with an online backup to
   `/home/ubuntu/backups/aimval-workshop/`, keeping 14 daily and 8 weekly copies.

## Checks

`node --test services/workshop/test/workshop.test.js`
