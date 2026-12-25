// @vitest-environment happy-dom
/* eslint-disable @typescript-eslint/no-non-null-assertion -- test lookups on a known fixture */
import { beforeEach, describe, expect, it, vi } from "vitest";
import { AiDrill, AiPlaylist, DrillRef, FeatureMatrix, Feature, Playlist, RoundResult } from "@vaim-coach/contracts";
import { HOOKS, probeAll } from "../src/index.js";
import { ensureButton, setBadge, TOP_RIGHT } from "../src/hooks/lobby-button.js";
import { listResults, onRound, RESULT_EVENT } from "../src/hooks/round-history.js";
import { listPlaylists, writePlaylist, deletePlaylist, resumeStart, startPlaylist, PLAYLISTS_KEY } from "../src/hooks/playlists.js";
import { listDrills, writeDrill, deleteDrill } from "../src/hooks/drills.js";
import { triggerUpdate } from "../src/hooks/updater.js";
import { watchPage } from "../src/hooks/page-watch.js";
import { installGame, aiDrill, STORAGE } from "./fixtures/game.js";

const ALL = Feature.options;

describe("feature matrix", () => {
  it("has exactly one hook per contract feature", () => {
    expect(HOOKS.map((h) => h.feature).sort()).toEqual([...ALL].sort());
  });

  it("every probe passes on the saved openVaim snapshot", () => {
    installGame();
    const m = FeatureMatrix.parse(probeAll(HOOKS));
    for (const f of ALL) expect(m[f], `${f}: ${m[f]?.detail}`).toMatchObject({ ok: true });
  });

  it("probes fail (and never throw) when openVaim changes", () => {
    installGame({ lobby: false, globals: false });
    localStorage.setItem("al-workshop-runs-v1", "{\"not\":\"a list\"}");
    localStorage.setItem(PLAYLISTS_KEY, "[1,2]");
    const m = FeatureMatrix.parse(probeAll(HOOKS));
    for (const f of ALL.filter((x) => x !== "pointerLockSleep" && x !== "gameLook" /* no settings saved = the defaults */)) expect(m[f]?.ok, f).toBe(false);
    expect(m.pointerLockSleep?.ok).toBe(true); // own fallback watcher
  });

  it("a probe that hits broken storage reports instead of throwing", () => {
    installGame();
    localStorage.setItem("al-workshop-runs-v1", "{oops");
    expect(probeAll(HOOKS).roundHistory).toMatchObject({ ok: false, detail: expect.stringContaining("probe threw") });
  });
});

describe("lobby button + badge", () => {
  beforeEach(() => { installGame(); });

  it("mounts first in the top-right slot, outside openVaim's own bar", () => {
    expect(ensureButton()).toBe(true);
    const host = document.querySelector(TOP_RIGHT)!;
    expect(host.firstElementChild?.classList.contains("vc-coach-btn")).toBe(true);
    expect(document.querySelector(".es-bar .vc-coach-btn")).toBeNull();
    ensureButton();
    expect(document.querySelectorAll(".vc-coach-btn")).toHaveLength(1);
  });

  it("shows the unreviewed count", () => {
    ensureButton();
    setBadge(3);
    const b = document.querySelector<HTMLElement>(".vc-coach-btn .vc-badge")!;
    expect(b.textContent).toBe("3");
    expect(b.hidden).toBe(false);
    setBadge(12);
    expect(b.textContent).toBe("9+");
    setBadge(0);
    expect(b.hidden).toBe(true);
  });

  it("pops the badge only when the count goes up", () => {
    setBadge(0);
    ensureButton();
    const b = document.querySelector<HTMLElement>(".vc-coach-btn .vc-badge")!;
    b.classList.remove("is-pop");
    setBadge(2);
    expect(b.classList.contains("is-pop")).toBe(true);
    b.classList.remove("is-pop");
    setBadge(1);
    expect(b.classList.contains("is-pop")).toBe(false);
    expect(document.querySelector(".vc-coach-btn svg")).not.toBeNull();
  });
});

describe("round history", () => {
  beforeEach(() => { installGame(); });

  it("reads finished rounds as RoundResult, oldest first, skipping deleted", () => {
    const results = listResults().map((r) => RoundResult.parse(r));
    expect(results.map((r) => r.at)).toEqual([1766160000000, 1766180000000]);
    expect(results[1]).toMatchObject({ code: "36afa3da2e3134c5", score: 41250, accuracy: 0.725, durationMs: 60000, playlistId: null });
    expect(listResults(1766170000000)).toHaveLength(1);
  });

  it("forwards each live round once, tagged with the running playlist", () => {
    const got: unknown[] = [];
    const off = onRound((r) => got.push(r));
    const record = (STORAGE.local["al-workshop-runs-v1"] as unknown[])[0];
    window.dispatchEvent(new CustomEvent(RESULT_EVENT, { detail: { record, source: "workshop", eligible: true } }));
    window.dispatchEvent(new CustomEvent(RESULT_EVENT, { detail: { record, source: "workshop", eligible: true } }));
    window.dispatchEvent(new CustomEvent(RESULT_EVENT, { detail: { record: { id: "bad" } } }));
    off();
    expect(got).toHaveLength(1);
    expect(RoundResult.parse(got[0])).toMatchObject({ playlistId: "ai000001", playlistRunId: "ai000001-1766180000000" });
  });
});

describe("playlists", () => {
  beforeEach(() => { installGame(); });
  const stored = () => JSON.parse(localStorage.getItem(PLAYLISTS_KEY)!) as Record<string, unknown>[];

  it("lists stored playlists as the Playlist contract", () => {
    const list = listPlaylists().map((p) => Playlist.parse(p));
    expect(list.map((p) => p.name)).toEqual(["My morning", "AI · Crosshair placement"]);
  });

  it("creates an AI playlist, drops unknown options, keeps the player's", () => {
    const input = AiPlaylist.parse({ id: "ai000002", name: "AI · Warmup", items: [{ code: "36afa3da2e3134c5", rounds: 2 }], opts: { shuffle: true, minScore: 5 } });
    const r = writePlaylist(input);
    expect(r).toMatchObject({ before: null, dropped: ["minScore"] });
    expect(stored()).toHaveLength(3);
    expect(stored()[0]).toEqual(STORAGE.local[PLAYLISTS_KEY] && (STORAGE.local[PLAYLISTS_KEY] as unknown[])[0]);
    expect(stored()[2]).toMatchObject({ id: "ai000002", opts: { auto: true, shuffle: true } });
  });

  it("updates an AI playlist and returns the old one for undo", () => {
    const r = writePlaylist(AiPlaylist.parse({ id: "ai000001", name: "AI · Crosshair placement", items: [{ code: "36afa3da2e3134c5", rounds: 1 }] }));
    expect(r.before).toMatchObject({ items: [{ rounds: 3 }] });
    expect(stored()[1]).toMatchObject({ items: [{ code: "36afa3da2e3134c5", rounds: 1 }], made: 1766100000000 });
  });

  it("never touches the player's playlists", () => {
    expect(() => writePlaylist({ id: "k3j2h1g0", name: "AI · Hijack", items: [{ code: "36afa3da2e3134c5", rounds: 1 }], opts: {} })).toThrow(/belongs to the player/);
    expect(() => deletePlaylist("k3j2h1g0")).toThrow(/belongs to the player/);
    expect(() => writePlaylist({ id: "x1", name: "No prefix", items: [{ code: "36afa3da2e3134c5", rounds: 1 }], opts: {} })).toThrow(/AI prefix/);
    expect(stored()).toEqual(STORAGE.local[PLAYLISTS_KEY]);
  });

  it("deletes an AI playlist", () => {
    expect(deletePlaylist("ai000001").before).toMatchObject({ name: "AI · Crosshair placement" });
    expect(stored().map((p) => p.id)).toEqual(["k3j2h1g0"]);
  });

  it("after writing a drill: loads the lobby again, then starts the playlist", async () => {
    vi.useFakeTimers();
    try {
      const game = installGame()!;
      await writeDrill(AiDrill.parse(aiDrill()));
      const reload = vi.fn();
      expect(startPlaylist("ai000001", reload)).toEqual({ started: false });
      expect(game.playlist.start).not.toHaveBeenCalled();
      vi.advanceTimersByTime(1000);
      expect(reload).toHaveBeenCalledOnce();
      resumeStart(() => { throw new Error("must start"); });
      vi.advanceTimersByTime(1000);
      expect(game.playlist.start).toHaveBeenCalledWith("ai000001");
      resumeStart(() => {}); // only once
      vi.advanceTimersByTime(1000);
      expect(game.playlist.start).toHaveBeenCalledOnce();
    } finally { vi.useRealTimers(); }
  });

  it("starts a playlist through openVaim's own start", () => {
    const game = installGame()!;
    expect(startPlaylist("ai000001")).toEqual({ started: true });
    expect(game.playlist.open).toHaveBeenCalledWith("ai000001");
    game.live.value = { pid: "k3j2h1g0", name: "My morning", phase: "playing" };
    expect(() => startPlaylist("ai000001")).toThrow(/already running/);
    expect(() => startPlaylist("nope")).toThrow(/not found/);
  });

  it("ends our own playlist that was left halfway, never the user's", () => {
    const game = installGame()!;
    game.live.value = { pid: "mine", name: "My playlist", phase: "paused" };
    expect(() => startPlaylist("ai000001")).toThrow(/already running/);
    game.live.value = { pid: "ai000001", name: "AI · Train this", phase: "paused" };
    expect(startPlaylist("ai000001")).toEqual({ started: true });
    expect(game.playlist.stop).toHaveBeenCalledOnce();
    // vAim shows the live name without the prefix: the stored playlist says whose it is.
    game.live.value = { pid: "ai000001", name: "Train this", phase: "paused" };
    expect(startPlaylist("ai000001")).toEqual({ started: true });
  });
});

describe("drills", () => {
  it("lists Creator drills as DrillRef", async () => {
    installGame();
    const refs = (await listDrills()).map((d) => DrillRef.parse(d));
    expect(refs.map((d) => [d.name, d.ai])).toEqual([["My own drill", false], ["AI · Micro flicks", true]]);
  });

  it("lists every source from the app's catalog, once per code", async () => {
    installGame();
    const w = window as unknown as Record<string, unknown>;
    w.__aimDrillCatalog = { list: async () => [
      { code: "2222222222222222", name: "AI · Micro flicks", source: "ai", type: "basic", mapId: "ascent" },
      { code: "aaaa000000000001", name: "Haven hold", source: "training", type: "Angle holding", mapId: "triad", installed: true },
      { code: "bbbb000000000001", name: "Small targets", source: "target", type: "Flicking", mapId: "range" },
      { code: "aaaa000000000002", name: "A Main", level: "Hard", source: "training", type: "Pre-aim", mapId: "ascent", installed: true },
      { code: "cccc000000000001", name: "AI · not Coach's", source: "community", type: "basic", mapId: null, installed: false },
      { code: "x", name: "bad code", source: "training" }, null,
    ] };
    try {
      const refs = (await listDrills()).map((d) => DrillRef.parse(d));
      expect(refs.map((d) => [d.code.slice(0, 4), d.source, d.ai, d.skill, d.installed])).toEqual([
        ["1111", "yours", false, undefined, undefined], ["2222", "ai", true, undefined, undefined],
        ["aaaa", "training", false, undefined, undefined], ["bbbb", "target", false, "Flicking", undefined], ["aaaa", "training", false, undefined, undefined],
        ["cccc", "community", false, undefined, false],
      ]);
      expect(refs.slice(2, 5).map((d) => [d.name, d.type, d.mapId])).toEqual([["Haven hold", "hold", "triad"], ["Small targets", null, null], ["A Main (Hard)", "aim", "ascent"]]);
    } finally { delete w.__aimDrillCatalog; }
  });

  it("falls back to the lobby's VALORANT Training list, and survives a broken catalog", async () => {
    const game = installGame()!;
    const w = window as unknown as Record<string, unknown>;
    w.__aimDrillCatalog = { list: () => { throw new Error("boom"); } };
    (game.lobby as unknown as Record<string, unknown>).drills = () => [{ code: "aaaa000000000001", name: "Haven hold", type: "hold", mapId: "triad" }];
    try {
      expect((await listDrills()).map((d) => d.source)).toEqual(["yours", "ai", "training"]);
    } finally { delete w.__aimDrillCatalog; }
  });

  it("creates an AI drill through the Creator save", async () => {
    const game = installGame()!;
    const r = await writeDrill(AiDrill.parse(aiDrill()));
    expect(r).toMatchObject({ created: true, before: null, reloadNeeded: true });
    expect(game.saved[0]).toMatchObject({ drill: { name: "AI · Pre-aim Ascent A main" }, type: "basic", doc: { schemaVersion: 2 } });
  });

  it("updates the AI drill with the same name in place", async () => {
    const game = installGame()!;
    const r = await writeDrill(AiDrill.parse(aiDrill("AI · Micro flicks")));
    expect(r).toMatchObject({ code: "2222222222222222", created: false, before: { note: "old" } });
    expect(game.studio).toHaveLength(2);
  });

  it("refuses bad docs and never deletes the player's drills", async () => {
    installGame();
    const bad = { ...aiDrill(), scene: { ...aiDrill().scene, doc: "{\"schemaVersion\":1}" } };
    await expect(writeDrill(bad)).rejects.toThrow(/schemaVersion/);
    await expect(deleteDrill("1111111111111111")).rejects.toThrow(/belongs to the player/);
    await expect(deleteDrill("2222222222222222")).resolves.toMatchObject({ before: { name: "AI · Micro flicks" } });
  });
});

describe("updater", () => {
  it("installs a verified available release and shows openVaim's panel", async () => {
    const game = installGame()!;
    await expect(triggerUpdate()).resolves.toMatchObject({ action: "installing", info: { available: "1.6.3", currentVersion: "1.6.2" } });
    expect(game.desktop.updates.install).toHaveBeenCalledOnce();
    expect(game.releaseUpdates.open).toHaveBeenCalled();
  });

  it("only opens the panel when nothing is installable", async () => {
    const game = installGame()!;
    game.updatesState.status = "latest";
    await expect(triggerUpdate()).resolves.toMatchObject({ action: "panel" });
    expect(game.desktop.updates.install).not.toHaveBeenCalled();
  });
});

describe("pointer-lock sleep", () => {
  it("uses openVaim's shared watcher when present", () => {
    installGame();
    const calls: unknown[] = [];
    (window as unknown as Record<string, unknown>).__aimWatchPage = (cb: unknown, o: unknown) => { calls.push(o); return new MutationObserver(() => {}); };
    watchPage(() => {}, { childList: true });
    expect(calls).toEqual([{ childList: true }]);
  });
});
