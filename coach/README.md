# AI coach

Reads your training rounds and your VALORANT replays, finds what costs you duels, and lets Claude or ChatGPT build drills
for it. Off by default and not part of the setup: the switch in Settings > General downloads it (`app/coach-link.js`,
`app/coach-package.js`), starts it and connects the assistants on that PC.

| Folder | What it is |
|---|---|
| `apps/coach` | The process that runs next to the game (`src/embed`), its database (DuckDB), local API, clip viewer, the Claude / ChatGPT connection |
| `packages/contracts` | The types of everything that crosses a boundary (zod) |
| `packages/adapter-openvaim` | The script in the game's page: reads rounds, writes drills and playlists |
| `packages/replay` | Replay to duels to numbers. The replay reader itself (vrfkit) is a separate download on the first import |
| `packages/drills` | Drill, playlist and warm-up templates |
| `packages/mcp` | The server that Claude and ChatGPT start: `openVaim.exe` as Node with `mcp.mjs` |
| `packages/viewer`, `packages/ui-theme` | The clip player and the look |

`npm run coach` in `app/` builds `app/build/coach-package/openVaim-coach.bin`, the file players download. In this folder:
`npx pnpm@10.28.0 install`, then `npx pnpm check` (types, lint, tests). `npx pnpm --filter @vaim-coach/coach run smoke`
runs the built coach in a real Electron.

## Rules the code refers to

1. It never changes the game's files. Everything goes through `packages/adapter-openvaim` while the game runs.
2. Only `packages/adapter-openvaim/src/hooks` knows the game's insides. A hook whose `probe()` fails turns its feature off.
3. Everything that crosses a boundary is parsed with `packages/contracts`.
4. No language model in the analysis. The same input gives the same result.
5. The replay reader, the analysis and the server for the assistants run apart from each other. No crash reaches the game.
6. Nothing heavy in the game's page, and nothing at all during a round.
7. What it writes into the game starts with `AI · ` and can be undone. The player's own drills and playlists stay untouched.
8. Local only: replays and numbers are never uploaded.
9. Tests use temporary profiles, never a real one.
10. No replays or personal data in git (`fixtures/`, see `.gitignore`).
