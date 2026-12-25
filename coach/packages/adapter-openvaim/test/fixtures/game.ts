// A fake openVaim page: the saved lobby DOM, storage snapshot and the game globals the hooks use
// (window.__aimDesktop.studio / .updates, __aimPlaylist, __aimLobby, __aimReleaseUpdates, __aimWatchPage).
import { vi } from "vitest";

// Made-up data in the shape of the openVaim 1.6.2 (26b770e) lobby: only the parts the hooks touch.
// Kept inline on purpose: no test data files in the repo.
export const LOBBY_HTML = `<div class="hall-root">
  <div class="hall-topnav">
    <nav class="hall-tabs"><button class="hall-tab is-active">VALORANT Training</button></nav>
    <div class="es-bar" data-sig="q|favorites">
      <button class="es-bar-btn">Favorites</button>
      <button class="es-bar-btn es-bar-updates" title="Check for updates">Updates</button>
      <div class="es-tools"><button class="es-bar-btn es-tools-btn">Tools</button></div>
    </div>
    <div class="hall-topnav-right"><div class="es-account-slot"></div></div>
  </div>
  <aside class="hall-rail"><button class="hall-rail-quick"><em>Quick start</em></button></aside>
  <div class="es-ml">
    <aside class="es-ml-side">
      <div class="es-ml-fan">
        <button class="es-ml-fanhead" data-act="fan">VALORANT Training</button>
        <button class="es-ml-band on" data-act="map" data-val="" aria-pressed="true"><i class="pic"></i><span class="ic"></span><span class="nm">All maps</span><span class="n">9</span></button>
        <button class="es-ml-band" data-act="map" data-val="Ascent" aria-pressed="false"><i class="pic" style="background-image:url(&quot;/aim-maps/ascent.cover.webp&quot;)"></i><span class="ic"></span><span class="nm">Ascent</span><span class="n">4</span></button>
        <button class="es-ml-band" data-act="map" data-val="triad" aria-pressed="false"><i class="pic" style="background-image:url(/aim-maps/triad.cover.webp)"></i><span class="ic"></span><span class="nm">Haven</span><span class="n">5</span></button>
        <button class="es-ml-band is-playlists" data-act="playlists"><i class="pic"></i><span class="ic is-drawn"></span><span class="nm">Playlists</span><span class="n">2</span></button>
        <button class="es-ml-band is-create" data-act="create"><i class="pic"></i><span class="ic is-drawn"></span><span class="nm">Create</span></button>
      </div>
    </aside>
    <div class="es-ml-stage"><div class="es-ml-plan"></div><div class="es-ml-foot"></div></div>
  </div>
  <div class="hall-bottombar"></div>
</div>
`;

export const STORAGE: { local: Record<string, unknown>; session: Record<string, unknown> } = {
  "local": {
    "al-workshop-runs-v1": [
      {
        "id": "r3",
        "shareCode": "36afa3da2e3134c5",
        "sceneHash": "a1b2c3d4e5f60718",
        "name": "Easy-Abyss — A Main, pre-aim",
        "end": "time",
        "createdAt": 1766180000000,
        "seconds": 60,
        "score": 41250,
        "accuracy": 72.5,
        "damage": null,
        "killed": 31,
        "total": 40,
        "firstShotHitRate": 0.6
      },
      {
        "id": "r2",
        "shareCode": "b07c4a1e8d2f0612",
        "sceneHash": "ffeeddccbbaa9988-rgold",
        "name": "BOT TRACKING",
        "end": "cleared",
        "createdAt": 1766170000000,
        "seconds": 45.5,
        "score": 9800,
        "accuracy": 55,
        "damage": 1200,
        "killed": 10,
        "total": 10,
        "deletedAt": 1766175000000
      },
      {
        "id": "r1",
        "shareCode": "36afa3da2e3134c5",
        "sceneHash": "a1b2c3d4e5f60718",
        "name": "Easy-Abyss — A Main, pre-aim",
        "end": "died",
        "createdAt": 1766160000000,
        "seconds": 30,
        "score": 20000,
        "accuracy": 64,
        "damage": null,
        "killed": 12,
        "total": null,
        "firstPlacementAccuracy": "0.5"
      }
    ],
    "es-playlists-v1": [
      {
        "id": "k3j2h1g0",
        "name": "My morning",
        "items": [
          {
            "code": "36afa3da2e3134c5",
            "rounds": 2
          }
        ],
        "opts": {
          "auto": true,
          "shuffle": false
        },
        "made": 1766000000000
      },
      {
        "id": "ai000001",
        "name": "AI · Crosshair placement",
        "items": [
          {
            "code": "36afa3da2e3134c5",
            "rounds": 3,
            "secs": 60
          }
        ],
        "opts": {
          "auto": true
        },
        "made": 1766100000000
      }
    ]
  },
  "session": {
    "es-playlist-live-v1": {
      "pid": "ai000001",
      "name": "AI · Crosshair placement",
      "startedAt": 1766180000000,
      "phase": "playing",
      "i": 0,
      "r": 0
    }
  }
};

export interface StudioEntry { code: string; name: string; note: string; mapId: string | null; type: string; updated: string; drill: Record<string, unknown> }

// eslint-disable-next-line @typescript-eslint/no-explicit-any
type Any = any;

export function installGame(opts: { lobby?: boolean; storage?: boolean; globals?: boolean } = {}) {
  const { lobby = true, storage = true, globals = true } = opts;
  document.body.className = "";
  document.body.innerHTML = lobby ? LOBBY_HTML : "";
  localStorage.clear();
  sessionStorage.clear();
  if (storage) {
    for (const [k, v] of Object.entries(STORAGE.local)) localStorage.setItem(k, JSON.stringify(v));
    for (const [k, v] of Object.entries(STORAGE.session)) sessionStorage.setItem(k, JSON.stringify(v));
  }
  const w = window as Any;
  for (const k of ["__aimDesktop", "__aimPlaylist", "__aimLobby", "__aimReleaseUpdates", "__aimWatchPage", "__aimWorkshopRuns", "__coach", "__coachReceive"]) Reflect.deleteProperty(w, k);
  if (!globals) return null;

  const studio: StudioEntry[] = [
    { code: "1111111111111111", name: "My own drill", note: "", mapId: null, type: "basic", updated: "2026-12-01 10:00:00", drill: { name: "My own drill" } },
    { code: "2222222222222222", name: "AI · Micro flicks", note: "old", mapId: "ascent", type: "basic", updated: "2026-12-02 10:00:00", drill: { name: "AI · Micro flicks", note: "old" } },
  ];
  let nextCode = 0xa000;
  const saved: unknown[] = [];
  const updatesState = { status: "available", currentVersion: "1.6.2", release: { version: "1.6.3" }, supported: true, progress: 0, error: null };
  const live = { value: null as Any };
  const game = {
    studio, saved, updatesState, live,
    desktop: {
      studio: {
        list: vi.fn(async () => studio.map((e) => ({ ...e }))),
        get: vi.fn(async (code: string) => studio.find((e) => e.code === code)?.drill ?? null),
        save: vi.fn(async (payload: Any) => {
          if (!payload?.doc || payload.doc.schemaVersion !== 2 || !payload.doc.meta) throw new Error("The drill could not be turned into a game scene.");
          saved.push(payload);
          const old = payload.drill.code ? studio.find((e) => e.code === payload.drill.code) : undefined;
          const code = old ? old.code : (nextCode++).toString(16).padStart(16, "0");
          const entry: StudioEntry = { code, name: payload.drill.name, note: payload.drill.note, mapId: payload.doc.environment?.map ?? null, type: payload.type, updated: "now", drill: { ...payload.drill, code } };
          if (old) Object.assign(old, entry); else studio.unshift(entry);
          return { code, drill: entry.drill };
        }),
        remove: vi.fn(async (code: string) => { const i = studio.findIndex((e) => e.code === code); if (i >= 0) studio.splice(i, 1); }),
      },
      updates: {
        state: vi.fn(async () => ({ ...updatesState })),
        check: vi.fn(async () => ({ ...updatesState })),
        install: vi.fn(async () => ({ ...updatesState, status: "downloading" })),
        onState: vi.fn(() => () => {}),
      },
    },
    playlist: {
      open: vi.fn(),
      start: vi.fn((id: string) => { live.value = { pid: id }; }),
      stop: vi.fn(() => { live.value = null; }),
      get live() { return live.value; },
    },
    lobby: { ready: vi.fn(() => true), repaint: vi.fn() },
    releaseUpdates: { open: vi.fn() },
  };
  w.__aimDesktop = game.desktop;
  w.__aimPlaylist = game.playlist;
  w.__aimLobby = game.lobby;
  w.__aimReleaseUpdates = game.releaseUpdates;
  w.__aimWorkshopRuns = { pushRun: () => {} };
  return game;
}

export const sceneDoc = () => ({
  schemaVersion: 2,
  meta: { id: "ws-x", name: "x", seed: 1, createdAt: 0 },
  environment: { map: "ascent" }, blocks: [], playerSpawn: {}, spawners: [], actors: [], rules: { duration: 60 },
});

export const aiDrill = (name = "AI · Pre-aim Ascent A main") => ({
  item: { name, description: "Pre-aim the A main angles.", type: "basic" as const, mapId: "ascent", shareCode: "0123456789abcdef", sceneKey: "set-0123456789abcdef", sort: 100 },
  scene: { shareCode: "0123456789abcdef", doc: JSON.stringify(sceneDoc()), schemaVersion: 2 },
});
