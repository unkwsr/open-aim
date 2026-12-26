import { mkdtemp, readFile, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterEach, describe, expect, it, vi } from "vitest";
import { ClipTrack, DEFAULT_LOOK, type Clip } from "@vaim-coach/contracts";
import { PovMatch, COLORS, Playback, TrackIndex, buildScene, drawScene, fitTransform, layout, type Ctx2D } from "@vaim-coach/viewer";
import { MinimapStore, ViewerError, PovServer, ViewerService, buildClipTrack, povMatch, mapKey, viewerHtml, type ViewerDb, type ViewerWindow } from "../src/viewer/index.js";
import { CLIPS, ENGAGEMENTS, ME, VIEWER, fixtureData, fixtureMatch } from "./t6-fixture.js";

function fakeDb(clips: Clip[] = CLIPS.map((c) => ({ ...c }))): ViewerDb & { clips: Clip[] } {
  return {
    clips,
    getClip: async (id) => clips.find((c) => c.id === id) ?? null,
    listClips: async (q) => clips.filter((c) => !q.matchId || c.matchId === q.matchId),
    markReviewed: async (id, note) => {
      const c = clips.find((x) => x.id === id);
      if (!c) return null;
      Object.assign(c, { status: "reviewed", note: note || null, reviewedAt: 1 });
      return c;
    },
  };
}

function setup(extra: Partial<ConstructorParameters<typeof ViewerService>[0]> = {}) {
  const db = fakeDb();
  const shown: unknown[] = [];
  const window: ViewerWindow = { show: async (p) => void shown.push(p) };
  const service = new ViewerService({ db, source: { mapOf: async () => "Ascent", loadMatch: async () => fixtureData() }, window, ...extra });
  return { db, shown, service };
}

/** Records the calls drawScene makes, with the fill colour at each fillRect. */
function recorder() {
  const rects: { style: unknown; x: number; y: number; w: number; h: number }[] = [];
  const texts: string[] = [];
  const ctx = {
    fillStyle: "" as unknown,
    strokeStyle: "" as unknown,
    lineWidth: 1,
    globalAlpha: 1,
    font: "",
    textAlign: "left",
    textBaseline: "alphabetic",
    save() {},
    restore() {},
    clearRect() {},
    strokeRect() {},
    beginPath() {},
    closePath() {},
    moveTo() {},
    lineTo() {},
    arc() {},
    fill() {},
    stroke() {},
    drawImage() {},
    setLineDash() {},
    rect() {},
    clip() {},
    fillRect(x: number, y: number, w: number, h: number) {
      rects.push({ style: this.fillStyle, x, y, w, h });
    },
    fillText(t: string) {
      texts.push(t);
    },
  };
  return { ctx: ctx as unknown as Ctx2D, rects, texts };
}

describe("T6 buildClipTrack", () => {
  it("draws aim rays when the engagement names the enemy by pawn NetGUID, as real replays do", () => {
    const d = fixtureData();
    const engagements = d.engagements.map((e) => ({ ...e, enemyGuid: e.enemyGuid === "e1" ? "30" : "4" }));
    const ct = buildClipTrack({ ...d, engagements, clips: CLIPS, clip: CLIPS[0] as Clip, viewer: VIEWER });
    expect(ct.rays.length).toBeGreaterThan(0);
    expect(ct.rays[0]?.enemyHead.slice(0, 2)).toEqual([2000, 300]);
  });

  it("builds a valid round-relative ClipTrack with ticks, top clips and loop window", () => {
    const ct = buildClipTrack({ ...fixtureData(), clips: CLIPS, clip: CLIPS[0] as Clip, viewer: VIEWER });
    expect(() => ClipTrack.parse(ct)).not.toThrow();
    expect(ct.track.round).toBe(0);
    expect(ct.track.durationMs).toBe(40_000);
    expect(ct.track.samples.every((s) => s.t >= 0 && s.t <= 40_000)).toBe(true);
    expect(ct.track.ticks.map((t) => [t.engagementId, t.top, t.clipId])).toEqual([
      ["eng-a", false, null],
      ["eng-b", true, "clip-1"],
    ]);
    expect(ct.loop).toEqual({ fromT: 10_000, toT: 14_000 });
    expect(ct.track.players.find((p) => p.guid === ME)).toMatchObject({ isMe: true, team: "ally" });
    expect(ct.track.players.find((p) => p.guid === "e1")?.team).toBe("enemy");
    expect(ct.track.events.map((e) => e.kind)).toEqual(["shot", "kill"]);
    // Rays stop when the enemy dies (13 s) and carry the calibrated heights.
    expect(ct.rays.length).toBeGreaterThan(0);
    expect(Math.max(...ct.rays.map((r) => r.t))).toBeLessThan(13_000);
    expect(ct.rays[0]?.eye[2]).toBe(140);
    expect(ct.rays[0]?.enemyHead[2]).toBe(150);
    // Victim marked dead after the kill.
    const e1 = ct.track.samples.filter((s) => s.guid === "e1");
    expect(e1.find((s) => s.t > 13_100)?.alive).toBe(false);
  });

  it("follows a reconnected player's second pawn", () => {
    const ct = buildClipTrack({ ...fixtureData(), clips: CLIPS, clip: CLIPS[1] as Clip, viewer: VIEWER });
    expect(ct.track.samples.some((s) => s.guid === "e1")).toBe(true);
  });

  it("fails clearly when the engagement is missing", () => {
    expect(() => buildClipTrack({ ...fixtureData(), engagements: [], clips: CLIPS, clip: CLIPS[0] as Clip, viewer: VIEWER })).toThrow(/engagement/);
  });
});

describe("T6 viewer plays the fixture replay and jumps to each top clip", () => {
  it("opens at the clip, J/K through all three top clips, loops and renders red top ticks", async () => {
    const { service, shown } = setup();
    const payload = await service.open("clip-2");
    expect(shown).toHaveLength(1);
    expect(payload.clips.map((c) => c.clip.id)).toEqual(["clip-1", "clip-2", "clip-3"]);

    const pb = new Playback(payload.clips, { speeds: payload.speeds, startClipId: payload.startClipId });
    expect(pb.clip.clip.id).toBe("clip-2");
    pb.prev(); // J
    const visited: string[] = [];
    for (let i = 0; i < 4; i++) {
      const ct = pb.clip;
      visited.push(ct.clip.id);
      expect(pb.t).toBe(ct.loop.fromT);
      const eng = ENGAGEMENTS.find((e) => e.id === ct.track.ticks.find((k) => k.clipId === ct.clip.id)?.engagementId);
      expect(eng).toBeDefined();

      // Play to first sight: the scene has my cone, both rays and the clip's enemy marked.
      const idx = new TrackIndex(ct.track, ct.rays);
      const tf = fitTransform(ct.track.samples);
      pb.advance((eng?.firstSightMs ?? 0) - pb.t);
      const scene = buildScene(ct, idx, pb.t, tf, { coneHalfAngleDeg: payload.coneHalfAngleDeg });
      expect(scene.cone).not.toBeNull();
      expect(scene.rays).not.toBeNull();
      expect(scene.dots.find((d) => d.target)?.guid).toBe(eng?.enemyGuid);
      expect(scene.timeline.ticks.filter((k) => k.current)).toHaveLength(1);
      expect(scene.stamp).toMatch(new RegExp(`^R${ct.clip.round + 1} `));

      const { ctx, rects } = recorder();
      drawScene(ctx, scene, layout(800, 600));
      const l = layout(800, 600);
      const tickRects = rects.filter((r) => r.y >= l.timeline.y && r.h < l.timeline.h + 1 && r.w < l.timeline.w);
      const red = tickRects.filter((r) => r.style === COLORS.top);
      expect(red.length).toBe(scene.timeline.ticks.filter((k) => k.top).length);

      // Loop: playing past the end wraps back into the loop window.
      pb.advance(ct.loop.toT - pb.t + 500);
      expect(pb.t).toBeGreaterThanOrEqual(ct.loop.fromT);
      expect(pb.t).toBeLessThan(ct.loop.fromT + 1000);
      pb.next(); // K
    }
    expect(visited).toEqual(["clip-1", "clip-2", "clip-3", "clip-3"]);
  });

  it("aim ray vs head ray reads 'left' when the enemy is to the right (§6 signs)", async () => {
    const { service } = setup();
    const payload = await service.payload("clip-1");
    const ct = payload.clips[0] as ClipTrack;
    const scene = buildScene(ct, new TrackIndex(ct.track, ct.rays), 12_000, fitTransform(ct.track.samples), { coneHalfAngleDeg: 51.5 });
    expect(scene.rays?.yawErr).toBeCloseTo((Math.atan2(300, 2000) * 180) / Math.PI, 1);
    expect(scene.rays?.yawErr).toBeGreaterThan(0);
    const { ctx, texts } = recorder();
    drawScene(ctx, scene, layout(800, 600));
    expect(texts.some((t) => /9° left/.test(t))).toBe(true);
  });
});

describe("T6 mark reviewed + note", () => {
  it("stores the note, reports applied and calls onReviewed (badge refresh)", async () => {
    const onReviewed = vi.fn();
    const { service, db } = setup({ onReviewed });
    const ack = await service.markReviewed({ clipId: "clip-1", note: "sat left again" });
    expect(ack).toEqual({ status: "applied", id: "clip-1", inboxId: null });
    expect(db.clips[0]).toMatchObject({ status: "reviewed", note: "sat left again" });
    expect(onReviewed).toHaveBeenCalledOnce();
    const payload = await service.payload("clip-1");
    expect(payload.review["clip-1"]).toEqual({ status: "reviewed", note: "sat left again" });
  });

  it("rejects malformed window input and unknown clips", async () => {
    const { service } = setup();
    await expect(service.markReviewed({ clipId: "", note: 1 })).rejects.toThrow();
    await expect(service.markReviewed({ clipId: "nope", note: "" })).rejects.toBeInstanceOf(ViewerError);
  });
});

describe("T6 degrade gracefully", () => {
  it("reports no_data when the Parquet is gone, and not_found for unknown clips", async () => {
    const log = vi.fn();
    const { service } = setup({ source: { mapOf: async () => null, loadMatch: async () => null }, log });
    await expect(service.open("clip-1")).rejects.toMatchObject({ code: "no_data" });
    expect(log).toHaveBeenCalledWith("warn", expect.any(String), expect.any(Object));
    await expect(service.open("missing")).rejects.toMatchObject({ code: "not_found" });
  });

  it("skips a clip that can't be built but still opens the requested one", async () => {
    const data = fixtureData();
    data.engagements = data.engagements.filter((e) => e.id !== "eng-d");
    const { service } = setup({ source: { mapOf: async () => "Ascent", loadMatch: async () => data } });
    const payload = await service.payload("clip-1");
    expect(payload.clips.map((c) => c.clip.id)).toEqual(["clip-1", "clip-2"]);
  });
});

describe("T6 minimap cache", () => {
  let dir = "";
  afterEach(async () => {
    if (dir) await rm(dir, { recursive: true, force: true });
  });

  const api = {
    status: 200,
    data: [
      { displayName: "Ascent", mapUrl: "/Game/Maps/Ascent/Ascent", displayIcon: "https://media.example/ascent.png", xMultiplier: 7e-5, yMultiplier: -7e-5, xScalarToAdd: 0.81, yScalarToAdd: 0.57 },
      { displayName: "The Range", mapUrl: "/Game/Maps/Poveglia/Range", displayIcon: null, xMultiplier: 0, yMultiplier: 0, xScalarToAdd: 0, yScalarToAdd: 0 },
      { displayName: "Broken", mapUrl: "/Game/Maps/X/X" },
    ],
  };
  const png = Buffer.from([0x89, 0x50, 0x4e, 0x47]);

  it("fetches once, caches transforms + image, then works offline", async () => {
    dir = await mkdtemp(join(tmpdir(), "t6-maps-"));
    const fetchFn = vi.fn(async (url: string | URL | Request) =>
      String(url).endsWith(".png") ? new Response(png) : new Response(JSON.stringify(api)),
    );
    const store = new MinimapStore({ dir, fetch: fetchFn as typeof fetch });
    const m = await store.get("Ascent");
    expect(m).toMatchObject({ mapId: "Ascent", xMultiplier: 7e-5, yScalarToAdd: 0.57 });
    expect(m?.imageUrl).toBe(`data:image/png;base64,${png.toString("base64")}`);
    expect(JSON.parse(await readFile(join(dir, "maps.json"), "utf8")).maps).toHaveLength(2);

    const offline = vi.fn(async () => {
      throw new Error("offline");
    });
    const again = new MinimapStore({ dir, fetch: offline as typeof fetch });
    expect((await again.get("/Game/Maps/Ascent/Ascent"))?.imageUrl).toMatch(/^data:image\/png/);
    expect(offline).not.toHaveBeenCalled();
  });

  it("returns null (viewer fits positions) when offline with no cache", async () => {
    dir = await mkdtemp(join(tmpdir(), "t6-maps-"));
    const log = vi.fn();
    const store = new MinimapStore({ dir, log, fetch: (async () => new Response("nope", { status: 503 })) as typeof fetch });
    expect(await store.get("Ascent")).toBeNull();
    expect(log).toHaveBeenCalled();
    expect(mapKey("/Game/Maps/Duality/Duality")).toBe("duality");
  });
});

describe("T6 viewer window document", () => {
  it("inlines the bundle under a no-network CSP and escapes </script", () => {
    const html = viewerHtml('console.log("</script>")');
    expect(html).toContain("default-src 'none'");
    expect(html).not.toContain('"</script>"');
    expect(fixtureMatch().map).toBe("Ascent");
  });
});

describe("3D match player", () => {
  const look = DEFAULT_LOOK;
  const build = () => povMatch({ data: fixtureData(), clips: CLIPS, startClipId: CLIPS[0]?.id ?? "", viewer: VIEWER, assets: { rig: null, files: {} } });

  it("holds the whole match: every round, the clips as mistakes, the other fights, everyone's movement", () => {
    const { match, motion } = build();
    expect(PovMatch.parse(match)).toEqual(match);
    expect(match.rounds).toHaveLength(fixtureMatch().rounds.length);
    expect(match.marks.filter((m) => m.top).map((m) => m.id).sort()).toEqual(CLIPS.map((c) => c.id).sort());
    expect(match.marks).toHaveLength(ENGAGEMENTS.length);
    for (const m of match.marks) expect(m.from <= m.sight && m.sight <= m.to).toBe(true);
    const rows = match.motion.reduce((n, r) => n + r.rows, 0);
    expect(motion.byteLength).toBe(rows * 6 * 4);
    expect(match.players.find((p) => p.guid === ME)?.team).toBe("ally");
  });

  it("serves only what it was given, behind its random path", async () => {
    const seen: string[] = [];
    const errors: string[] = [];
    const dir = await mkdtemp(join(tmpdir(), "pov-"));
    await writeFile(join(dir, "m.glb"), "map");
    const s = await PovServer.start({
      setup: { look, speeds: [1], files: ["map.glb"] }, files: { "map.glb": join(dir, "m.glb") },
      match: async () => ({ ...build(), files: {} }), pageJs: "1",
      onReviewed: async (id) => void seen.push(`done ${id}`),
      onTrain: async () => { throw new Error("openVaim is not running"); },
      onError: (e) => void errors.push(e.message), log: () => {},
    });
    try {
      expect(await (await fetch(`${s.url}map.glb`)).text()).toBe("map");
      expect((await (await fetch(`${s.url}match.json`)).json() as { me: string }).me).toBe(ME);
      for (const bad of [`${s.url}other`, `${s.url}..%2f..%2fm.glb`, `${new URL(s.url).origin}/map.glb`]) expect((await fetch(bad)).status).toBe(404);
      expect((await fetch(`${s.url}reviewed/a%3Ab`, { method: "POST" })).status).toBe(204);
      expect((await fetch(`${s.url}train/x`, { method: "POST" })).status).toBe(500);
      const noClaude = await fetch(`${s.url}claude`, { method: "POST" });
      expect(noClaude.status).toBe(200);
      expect(await noClaude.json()).toMatchObject({ ok: false, message: expect.stringContaining("tray") });
      await fetch(`${s.url}error`, { method: "POST", body: "no WebGL" });
      expect(seen).toEqual(["done a:b"]);
      expect(errors).toEqual([expect.stringContaining("no WebGL")]);
    } finally {
      s.close();
      await rm(dir, { recursive: true, force: true });
    }
  });

  it("answers Connect to Claude with the writer's result as JSON", async () => {
    let calls = 0;
    const s = await PovServer.start({
      setup: { look, speeds: [1], files: [] }, files: {},
      match: async () => ({ ...build(), files: {} }), pageJs: "1",
      onReviewed: async () => {}, onTrain: async () => {},
      onClaude: async () => ({ ok: true, message: "Claude Desktop connected.", clients: [] } as { ok: boolean; message: string }),
      onError: () => {}, log: () => {},
    });
    const failing = await PovServer.start({
      setup: { look, speeds: [1], files: [] }, files: {},
      match: async () => ({ ...build(), files: {} }), pageJs: "1",
      onReviewed: async () => {}, onTrain: async () => {},
      onClaude: async () => { calls++; throw new Error("boom"); },
      onError: () => {}, log: () => {},
    });
    try {
      const r = await fetch(`${s.url}claude`, { method: "POST" });
      expect(r.status).toBe(200);
      expect(r.headers.get("content-type")).toBe("application/json");
      expect(await r.json()).toEqual({ ok: true, message: "Claude Desktop connected." });
      expect((await fetch(`${s.url}deaths`, { method: "POST" })).status).toBe(204);
      expect((await fetch(`${failing.url}claude`, { method: "POST" })).status).toBe(500);
      expect(calls).toBe(1);
    } finally {
      s.close();
      failing.close();
    }
  });

  it("falls back to the minimap without openVaim or its map", async () => {
    const id = CLIPS[0]?.id ?? "";
    const showPov = vi.fn();
    for (const exe of [null, "C:/nowhere/openVaim.exe"]) {
      const shown: unknown[] = [];
      const { service } = setup({ window: { show: async (p) => void shown.push(p), showPov }, pov: { game: async () => exe, pageJs: async () => "" } });
      await service.watch(id);
      expect(shown).toHaveLength(1);
    }
    expect(showPov).not.toHaveBeenCalled();
  });
});
