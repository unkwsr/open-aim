// aimval-boards-v1 (25 Dec 2026): AIMVAL plays the same Workshop drills, so its scores show on the same boards.
// Read only. With AIMVAL's service offline the boards look exactly as before.
const API = "https://bambooz.dev/aimval/workshop/v1";
const KEEP_MS = 5 * 60_000, RETRY_MS = 60_000, WAIT_MS = 1500;
const number = (value) => (typeof value === "number" && Number.isFinite(value) ? value : null);
// Same rule as the service: more points, or the same points in less time.
const beats = (a, b) => a.score > b.score || (a.score === b.score && a.seconds < b.seconds);

function toRow(entry) {
  const score = number(entry?.score), seconds = number(entry?.seconds), accuracy = number(entry?.accuracy);
  if (score === null || seconds === null || typeof entry.name !== "string") return null;
  return { name: entry.name.slice(0, 40) + " (AIMVAL)", score, seconds,
    accuracy: accuracy === null ? null : accuracy * 100, at: entry.createdUtc, aimval: true };
}

function createAimvalBoards({ fetchImpl = globalThis.fetch, now = Date.now } = {}) {
  const cache = new Map(); // route -> { until, promise }
  let pausedUntil = 0; // slow or broken: every board skips AIMVAL for a minute instead of each waiting for it
  function read(route) {
    const saved = cache.get(route);
    if (saved && saved.until > now()) return saved.promise;
    if (pausedUntil > now()) return null;
    const entry = { until: now() + KEEP_MS };
    entry.promise = fetchImpl(API + route, { signal: AbortSignal.timeout(WAIT_MS) })
      .then((response) => {
        if (response.status === 404) return null; // a drill AIMVAL does not have
        if (!response.ok) throw new Error("AIMVAL answered " + response.status);
        return response.json();
      })
      .catch(() => { entry.until = pausedUntil = now() + RETRY_MS; return null; });
    cache.set(route, entry);
    return entry.promise;
  }
  const scores = (code) => read("/workshop/" + code + "/scores?period=rolling&limit=100&source=aimval");

  // Takes openVaim's board and gives back a new one, so the caller's copy keeps the ranks its own service sent.
  async function merge(code, board, limit = 5) {
    if (!Array.isArray(board?.top)) return board;
    const data = await scores(code);
    const theirs = (Array.isArray(data?.top) ? data.top : []).map(toRow).filter(Boolean);
    if (!theirs.length) return board;
    // place: the rank openVaim's own service knows this row by (Watch asks for a run by it).
    const top = [...board.top.map((row) => ({ ...row, place: row.rank })), ...theirs]
      .sort((a, b) => (beats(a, b) ? -1 : beats(b, a) ? 1 : 0))
      .slice(0, limit).map((row, i) => ({ ...row, rank: i + 1 }));
    const me = board.me && { ...board.me, place: board.me.rank, rank: board.me.rank + theirs.filter((row) => beats(row, board.me)).length };
    return { ...board, top, me, players: (board.players || 0) + Math.max(theirs.length, number(data.playerCount) || 0) };
  }

  async function mergeIndex(boards, mine) {
    const theirs = (await read("/boards?source=aimval"))?.boards || {};
    const merged = { ...boards }, ranks = { ...mine };
    await Promise.all(Object.entries(theirs).map(async ([code, board]) => {
      const leader = toRow(board?.leader), own = boards[code], me = mine[code];
      if (!leader) return;
      merged[code] = { ...own, players: (own?.players || 0) + (number(board.players) || 0),
        leader: own?.leader && !beats(leader, own.leader) ? own.leader : leader };
      if (me && number(me.score) !== null && beats(leader, me)) ranks[code] = (await merge(code, { top: [], me })).me;
    }));
    return { boards: merged, mine: ranks };
  }
  return { merge, mergeIndex };
}
module.exports = { createAimvalBoards };
