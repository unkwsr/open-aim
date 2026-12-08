# Bot only rooms and the Sunset join error

Ryan's report (8 Dec 2026): rooms with only bots may keep running with no real player in them. Joining a Sunset match once failed with an error.

## Facts

- The live game server keeps one loaded map (`maxLoadedMaps` must stay 1: one Ascent room peaks near 560 MB and the container limit is 588 MB). A room on another map cannot load while any room holds the loaded map.
- `engine/net/src/rooms.cpp` (876 lines) holds rooms, solo bot rooms (`room.bot`, `room.botClient`, `soloEndpoint`, 320 to 360) and closed sessions. `apps/server/map_cache.cpp` `load` (302) loads maps and `duel_map` (295).
- Lobby health on the VPS (`ssh minecraft-server curl localhost:7410/aimval/lobby/health`) reports API v2, AV14, AV3 and has no room listing route.

## Investigation

1. Read rooms.cpp and map_cache.cpp for when a room ends: human peer timeout, explicit leave, solo room when its only human leaves, session complete, and when the loaded map is released. Write each path down with line numbers.
2. Reproduce locally with a server built from main: start a Solo Duel on Ascent, kill the client (exact PID), then try to create a Sunset room. Record the error text the client shows and the server log.
3. Check whether a solo room's bot client keeps the room alive (the bot sends moves, so `moves[i].id` stays nonzero) after the human is gone.

## Change

1. A room with no human connected for N seconds (pick 10 s, the peer timeout) ends and releases its map, including solo bot rooms. Bots never count as players for keeping a room or a map alive.
2. When a join needs a different map while the slot is held by a live human room, the lobby returns a clear reason the client shows (for example "Server busy on Ascent, try again in a moment"), not a generic error. With a free slot, the old map unloads and the new one loads.
3. Add a lobby or admin route that lists rooms (map, mode, human count, bot count, age) for diagnostics, protected like the other admin routes.

## Tests and verification

- Rooms tests: a solo room ends when its human times out; a human room stays while one human is connected; map release happens after the room ends.
- Local server reproduction above succeeds: Sunset loads after the Ascent solo client is killed.
- Deploy to the live server only through the normal deploy (tools/server/build-linux.ps1, tools/server/deploy.ps1 -ServerId 38) and only after the game guard check, keeping `maxLoadedMaps` 1.
