// @vitest-environment happy-dom
// @vitest-environment-options { "url": "http://localhost:8000/aim" }
/* eslint-disable @typescript-eslint/no-non-null-assertion -- test lookups on a screen we just built */
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { BRIDGE_PROTOCOL, CoachToPage, MatchSummary, PageToCoach } from "@vaim-coach/contracts";
import { createRuntime, type Runtime } from "../src/runtime.js";
import { ensureRow, mapArtUrl, mapCodename, nativeReplays, REPLAYS_ACT, replaysArt, replaysHome, type ReplaysSource } from "../src/hooks/replays-home.js";
import { createReplays, EMPTY_TEXT, importText, relTime, REPLAYS_INTRO_MS, STAGGER_CAP, type ReplaysView } from "../src/ui/replays-view.js";
import { REPLAYS_STYLE_ID } from "../src/ui/replays-styles.js";
import { THEME_STYLE_ID } from "../src/theme.js";
import { installGame } from "./fixtures/game.js";

const NOW = Date.UTC(2026, 11, 21, 18, 0, 0);
const H = 3600_000;
/** Made-up matches, newest first, like Coach sends them. */
const match = (i: number, over: Partial<MatchSummary> = {}): MatchSummary => MatchSummary.parse({
  matchId: `m${i}`, map: ["Ascent", "Bind", "Haven"][i % 3], mapImage: i % 2 ? `https://img.test/map${i}.png` : null,
  mode: "Competitive", playedAt: NOW - i * 5 * H, score: i % 2 ? "13-9" : "8-13", result: i % 2 ? "win" : "loss",
  agent: "Jett", rounds: 22, mistakes: i % 4, unreviewed: i % 3 === 0 ? i % 4 : 0, status: "ready", ...over,
});
const LIST = [match(0), match(1), match(2), match(3), match(4, { status: "analyzing" }), match(5, { status: "failed", result: null })];

const ids = (root: ParentNode) => [...root.querySelectorAll<HTMLElement>(".vc-rp-card")]
  .filter((c) => !c.hidden).sort((a, b) => Number(a.style.order) - Number(b.style.order)).map((c) => c.dataset.match);
const opt = (root: ParentNode, filter: string, key: string) => root.querySelector<HTMLButtonElement>(`[data-filter=${filter}] [data-key="${key}"]`)!;

describe("replays view", () => {
  let view: ReplaysView;
  let watched: string[];
  let closed: number;
  beforeEach(() => {
    vi.useFakeTimers({ now: NOW, toFake: ["Date", "setTimeout", "clearTimeout"] });
    document.head.replaceChildren();
    document.body.replaceChildren();
    watched = []; closed = 0;
    view = createReplays(document.body, { onWatch: (id) => watched.push(id), onClose: () => closed++ });
  });
  afterEach(() => { view.destroy(); vi.useRealTimers(); });

  it("adds the theme and its styles once, stays closed and empty until opened", () => {
    createReplays(document.body, { onWatch: () => {}, onClose: () => {} }).destroy();
    expect(document.querySelectorAll(`#${THEME_STYLE_ID}`)).toHaveLength(1);
    expect(document.querySelectorAll(`#${REPLAYS_STYLE_ID}`)).toHaveLength(1);
    expect(view.element.hidden).toBe(true);
    expect(view.element.classList.contains("vc-root")).toBe(true);
    expect(view.element.getAttribute("role")).not.toBe("dialog"); // the game-dialog watcher must not close it
  });

  it("shows a loading state before the first list, then the cards", () => {
    view.show(48);
    expect(view.element.style.getPropertyValue("--vc-rp-top")).toBe("48px");
    expect(view.element.querySelectorAll(".vc-rp-skel").length).toBeGreaterThan(0);
    view.setMatches(LIST);
    expect(view.element.querySelectorAll(".vc-rp-skel")).toHaveLength(0);
    expect(view.element.querySelectorAll(".vc-rp-card")).toHaveLength(6);
  });

  it("renders each match as text only: map, mode, result, score, agent, time, mistakes", () => {
    view.setMatches([match(3, { map: "<b>Ascent</b>" }), match(1)]);
    expect(view.element.querySelector(".vc-rp-card")).toBeNull(); // nothing renders while closed
    view.show();
    const [a, b] = view.element.querySelectorAll<HTMLElement>(".vc-rp-card");
    expect(a!.querySelector(".vc-rp-map")!.textContent).toBe("<b>Ascent</b>");
    expect(a!.querySelector(".vc-rp-map b")).toBeNull();
    expect(a!.querySelector(".vc-rp-res")!.textContent).toBe("Victory");
    expect(a!.dataset.result).toBe("win");
    expect(a!.querySelector(".vc-rp-score")!.textContent).toBe("13-9");
    expect(a!.querySelector(".vc-rp-mode")!.textContent).toBe("Competitive");
    expect(a!.querySelector(".vc-rp-when")!.textContent).toBe("15h ago");
    expect(a!.querySelector(".vc-rp-chip")!.textContent).toBe("3 mistakes · 3 new");
    expect(a!.querySelector(".vc-rp-chip")!.classList.contains("vc-chip-coral")).toBe(true);
    expect(b!.querySelector(".vc-rp-chip")!.textContent).toBe("1 mistake · reviewed");
    const img = b!.querySelector("img")!;
    expect([img.getAttribute("loading"), img.getAttribute("decoding"), img.getAttribute("src")]).toEqual(["lazy", "async", "https://img.test/map1.png"]);
    img.dispatchEvent(new Event("error"));
    expect(b!.querySelector("img")).toBeNull(); // falls back to the tile
    expect(view.element.querySelector(".vc-rp-sub")!.textContent).toBe("2 matches · 3 new mistakes");
  });

  it("tries the injected map art in order, then the match's own art, then the tile", () => {
    view.destroy();
    view = createReplays(document.body, { onWatch: () => {}, onClose: () => {}, art: (m) => (m === "Bind" ? ["/big/bind.webp", "/small/bind.webp"] : []) });
    view.show();
    view.setMatches([match(1), match(2)]); // Bind with mapImage, Haven without
    const [bind, haven] = view.element.querySelectorAll<HTMLElement>(".vc-rp-card");
    const img = bind!.querySelector("img")!;
    expect(img.getAttribute("src")).toBe("/big/bind.webp");
    img.dispatchEvent(new Event("error"));
    expect(img.getAttribute("src")).toBe("/small/bind.webp");
    img.dispatchEvent(new Event("error"));
    expect(img.getAttribute("src")).toBe("https://img.test/map1.png");
    img.dispatchEvent(new Event("error"));
    expect(bind!.querySelector("img")).toBeNull();
    expect(haven!.querySelector("img")).toBeNull();
    expect(haven!.querySelector(".vc-rp-wm")!.textContent).toBe("Haven");
  });

  it("embeds over a rect and follows it", () => {
    view.show({ top: 60, left: 300, width: 900, height: 640 });
    const el = view.element;
    expect(el.dataset.embed).toBe("");
    expect([el.style.getPropertyValue("--vc-rp-left"), el.style.getPropertyValue("--vc-rp-width"), el.style.getPropertyValue("--vc-rp-height")]).toEqual(["300px", "900px", "640px"]);
    view.place({ top: 60, left: 280, width: 1000.4, height: 700 });
    expect(el.style.getPropertyValue("--vc-rp-width")).toBe("1000px");
    view.hide();
    view.show(40);
    expect(el.dataset.embed).toBeUndefined();
  });

  it("drops non-https art", () => {
    view.show();
    view.setMatches([{ ...match(1), mapImage: "javascript:alert(1)" }]);
    expect(view.element.querySelector("img")).toBeNull();
  });

  it("filters by map, result and new mistakes, and sorts by recent or most mistakes", () => {
    view.show();
    view.setMatches(LIST);
    const root = view.element;
    expect(ids(root)).toEqual(["m0", "m1", "m2", "m3", "m4", "m5"]);
    expect([...root.querySelectorAll("[data-filter=map] button")].map((b) => b.textContent)).toEqual(["All maps", "Ascent", "Bind", "Haven"]);
    opt(root, "map", "Ascent").click();
    expect(ids(root)).toEqual(["m0", "m3"]);
    opt(root, "map", "").click();
    opt(root, "result", "loss").click();
    expect(ids(root)).toEqual(["m0", "m2", "m4"]);
    opt(root, "result", "win").click();
    expect(ids(root)).toEqual(["m1", "m3"]);
    opt(root, "result", "all").click();
    root.querySelector<HTMLButtonElement>(".vc-rp-toggle")!.click();
    expect(ids(root)).toEqual(["m3"]);
    root.querySelector<HTMLButtonElement>(".vc-rp-toggle")!.click();
    opt(root, "sort", "mistakes").click();
    expect(ids(root)).toEqual(["m3", "m2", "m1", "m5", "m0", "m4"]);
    expect(opt(root, "sort", "mistakes").getAttribute("aria-pressed")).toBe("true");
    expect(opt(root, "sort", "recent").getAttribute("aria-pressed")).toBe("false");
    expect(root.querySelector(".vc-rp-count")!.textContent).toBe("6 matches");
  });

  it("shows a clearable note when no match passes the filters", () => {
    view.show();
    view.setMatches([match(1), match(2)]);
    opt(view.element, "map", "Bind").click();
    view.element.querySelector<HTMLButtonElement>(".vc-rp-toggle")!.click();
    const note = view.element.querySelector<HTMLElement>(".vc-rp-empty")!;
    expect(note.hidden).toBe(false);
    [...note.querySelectorAll("button")].find((b) => b.textContent === "Clear filters")!.click();
    expect(note.hidden).toBe(true);
    expect(ids(view.element)).toEqual(["m1", "m2"]);
  });

  it("opens ready matches, disables the rest with their state", () => {
    view.show();
    view.setMatches(LIST);
    const card = (id: string) => view.element.querySelector<HTMLButtonElement>(`[data-match=${id}]`)!;
    card("m1").click();
    expect(watched).toEqual(["m1"]);
    expect(card("m4").disabled).toBe(true);
    expect(card("m4").querySelector(".vc-rp-state")!.textContent).toBe("Analyzing");
    expect(card("m5").querySelector(".vc-rp-state")!.textContent).toBe("Analysis failed");
    card("m4").click();
    expect(watched).toEqual(["m1"]);
  });

  it("shows the empty state", () => {
    view.show();
    view.setMatches([]);
    const note = view.element.querySelector<HTMLElement>(".vc-rp-empty")!;
    expect(note.hidden).toBe(false);
    expect(note.textContent).toContain("No replays yet");
    expect(note.textContent).toContain(EMPTY_TEXT);
    expect(view.element.querySelector<HTMLElement>(".vc-rp-filters")!.hidden).toBe(true);
  });

  it("staggers only the first cards, plays the intro once per open", () => {
    view.setMatches(Array.from({ length: 30 }, (_, i) => match(i)));
    view.show();
    const el = view.element;
    expect(el.dataset.intro).toBe("");
    const stagger = [...el.querySelectorAll<HTMLElement>(".vc-rp-card")].map((c) => Number(c.style.getPropertyValue("--vc-i")));
    expect(Math.max(...stagger)).toBe(STAGGER_CAP);
    vi.advanceTimersByTime(REPLAYS_INTRO_MS);
    expect(el.dataset.intro).toBeUndefined();
    opt(el, "result", "win").click();
    expect(el.dataset.intro).toBeUndefined();
  });

  it("closes on Esc and on Back, and keeps keys from the game", () => {
    const game = vi.fn();
    document.addEventListener("keydown", game);
    view.show();
    view.element.dispatchEvent(new KeyboardEvent("keydown", { bubbles: true, key: "w" }));
    expect(game).not.toHaveBeenCalled();
    window.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape" }));
    expect(view.isOpen()).toBe(false);
    expect(closed).toBe(1);
    view.show();
    view.element.querySelector<HTMLButtonElement>(".vc-rp-back")!.click();
    expect(view.isOpen()).toBe(false);
    expect(closed).toBe(2);
    window.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape" }));
    expect(closed).toBe(2);
    document.removeEventListener("keydown", game);
  });

  it("says when a match was played", () => {
    expect(relTime(NOW - 30_000, NOW)).toBe("Just now");
    expect(relTime(NOW - 12 * 60_000, NOW)).toBe("12m ago");
    expect(relTime(NOW - 30 * H, NOW)).toBe("Yesterday");
    expect(relTime(NOW - 4 * 24 * H, NOW)).toBe("4d ago");
    expect(relTime(Date.UTC(2026, 11, 4, 12), NOW)).toBe("Dec 4");
    expect(relTime(Date.UTC(2025, 5, 2, 12), NOW)).toBe("Jun 2, 2025");
    expect(relTime(null, NOW)).toBe("");
  });
});

describe("openVaim map art", () => {
  beforeEach(() => installGame());

  it("maps display names, codenames and replay paths to openVaim's codenames", () => {
    expect(["Haven", "triad", "/Game/Maps/Triad/Triad", "Bind", "Lotus", "Abyss", "Corrode", "Summit", "Breeze", "The Range"].map(mapCodename))
      .toEqual(["triad", "triad", "triad", "duality", "jam", "infinity", "rook", "plummet", "foxtrot", "range"]);
    expect(mapCodename("Kasbah")).toBeNull();
    expect(mapCodename(null)).toBeNull();
  });

  it("lists covers biggest first, the small one alone where there is no big one, none for an unknown map", () => {
    expect(mapArtUrl("Split")).toEqual(["/local/loading/maps/bonsai.cover.webp", "/aim-maps/bonsai.cover.webp"]);
    expect(mapArtUrl("Abyss")).toEqual(["/aim-maps/infinity.cover.webp"]);
    expect(mapArtUrl("Kasbah")).toEqual([]);
  });

  it("puts the art the map picker shows first", () => {
    expect(replaysArt("Ascent")[0]).toBe("/aim-maps/ascent.cover.webp");
    expect(replaysArt("Ascent")).toHaveLength(2); // no duplicate
    expect(replaysArt("Haven")).toEqual(["/aim-maps/triad.cover.webp", "/local/loading/maps/triad.cover.webp"]); // band found by its data-val
  });
});

describe("Replays band and screen in the runtime", () => {
  const sent: PageToCoach[] = [];
  let rt: Runtime | undefined;
  let gameActs: string[] = [];
  const send = (json: string) => { sent.push(PageToCoach.parse(JSON.parse(json))); return true; };
  const flushAsync = () => new Promise((r) => setTimeout(r, 0));
  const msg = (type: string, extra: Record<string, unknown> = {}, id = `c-${type}`) => CoachToPage.parse({ ...extra, v: BRIDGE_PROTOCOL, id, type });
  const setLock = (on: boolean) => {
    Object.defineProperty(document, "pointerLockElement", { configurable: true, get: () => (on ? document.body : null) });
    document.dispatchEvent(new Event("pointerlockchange"));
  };
  const fan = () => document.querySelector<HTMLElement>(".es-ml-fan")!;
  const tab = () => document.querySelector<HTMLButtonElement>(".es-ml-fan > .es-ml-band.is-replays");
  const screen = () => document.querySelector<HTMLElement>(".vc-rp");
  const band = (val: string) => document.querySelector<HTMLButtonElement>(`.es-ml-fan [data-val="${val}"]`)!;

  beforeEach(async () => {
    rt?.dispose();
    sent.length = 0;
    setLock(false);
    installGame();
    // openVaim's one delegated lobby listener
    gameActs = [];
    document.querySelector(".es-ml")!.addEventListener("click", (e) => {
      const b = (e.target as Element).closest<HTMLElement>("button[data-act]");
      if (b) gameActs.push(`${b.dataset.act}:${b.dataset.val ?? ""}`);
    });
    rt = createRuntime({ send });
    await flushAsync();
  });
  afterEach(() => { rt?.dispose(); rt = undefined; }); // one runtime per page, as in the game

  it("puts a native picker band above Playlists, once, and back after the picker rebuilds", async () => {
    const row = tab()!;
    expect(row).not.toBeNull();
    expect(row.nextElementSibling!.classList.contains("is-playlists")).toBe(true);
    expect(row.dataset.act).toBe(REPLAYS_ACT);
    expect(row.dataset.act).not.toBe("map");
    expect([...row.children].map((c) => c.className)).toEqual(["pic", "ic is-drawn", "nm", "n"]);
    expect(row.querySelector(".nm")!.textContent).toBe("Replays");
    ensureRow();
    expect(document.querySelectorAll(".is-replays")).toHaveLength(1);
    expect(replaysHome.probe()).toMatchObject({ ok: true, detail: "Replays band in the map picker" });
    // openVaim repaints the picker: same fan, new children
    const kids = [...fan().children].filter((c) => !c.classList.contains("is-replays")).map((c) => c.cloneNode(true));
    fan().replaceChildren(...kids);
    await flushAsync();
    expect(tab()!.nextElementSibling!.classList.contains("is-playlists")).toBe(true);
    // without Playlists it goes above Create
    fan().querySelector(".is-playlists")!.remove();
    fan().replaceChildren(...[...fan().children].filter((c) => !c.classList.contains("is-replays")));
    await flushAsync();
    expect(tab()!.nextElementSibling!.classList.contains("is-create")).toBe(true);
  });

  it("probes on the lobby even while the picker is closed, and fails off the lobby", () => {
    fan().remove();
    expect(replaysHome.probe().ok).toBe(true);
    document.querySelector(".es-ml")!.remove();
    expect(replaysHome.probe().ok).toBe(false);
  });

  it("shows the match count, new mistakes and the newest map's art on the band", async () => {
    await rt!.receive(msg("matchList", { matches: LIST }));
    expect(sent.find((m) => m.type === "ack" && m.id === "c-matchList")).toMatchObject({ ok: true });
    expect(tab()!.querySelector(".n")!.textContent).toBe("1 new");
    expect(tab()!.querySelector<HTMLElement>(".pic")!.style.backgroundImage).toContain("/aim-maps/ascent.cover.webp");
    await rt!.receive(msg("matchList", { matches: [match(1)] }, "c-2"));
    expect(tab()!.querySelector(".n")!.textContent).toBe("1");
  });

  it("opens embedded over the lobby stage on click, posts replaysOpened, leaves openVaim's listener alone", async () => {
    await rt!.receive(msg("matchList", { matches: LIST }));
    tab()!.click();
    expect(gameActs).toEqual([]);
    expect(sent.some((m) => m.type === "replaysOpened")).toBe(true);
    expect(screen()!.hidden).toBe(false);
    expect(screen()!.dataset.embed).toBe("");
    expect(screen()!.parentElement).toBe(document.body); // never inside the stage openVaim repaints
    expect(document.querySelector(".es-ml-stage")!.children).toHaveLength(2);
    expect(tab()!.classList.contains("on")).toBe(true);
    expect(tab()!.getAttribute("aria-pressed")).toBe("true");
    expect(document.documentElement.hasAttribute("data-vc-replays")).toBe(true);
    expect(screen()!.querySelectorAll(".vc-rp-card")).toHaveLength(6);
    expect(screen()!.querySelector<HTMLImageElement>("[data-match=m0] img")!.getAttribute("src")).toBe("/aim-maps/ascent.cover.webp");
    await rt!.receive(msg("matchList", { matches: [match(7), ...LIST] }, "c-2"));
    expect(screen()!.querySelectorAll(".vc-rp-card")).toHaveLength(7);
  });

  it("closes when another band is clicked, and lets that click through to openVaim", () => {
    tab()!.click();
    band("Ascent").click();
    expect(gameActs).toEqual(["map:Ascent"]);
    expect(screen()!.hidden).toBe(true);
    expect(tab()!.classList.contains("on")).toBe(false);
    expect(document.documentElement.hasAttribute("data-vc-replays")).toBe(false);
    tab()!.click();
    document.querySelector<HTMLButtonElement>(".es-ml-fanhead")!.click();
    expect(screen()!.hidden).toBe(true);
    tab()!.click();
    document.querySelector<HTMLButtonElement>(".hall-tab")!.click();
    expect(screen()!.hidden).toBe(true);
  });

  it("closes when the stage leaves the page", async () => {
    tab()!.click();
    document.querySelector(".es-ml-stage")!.remove();
    await flushAsync();
    expect(screen()!.hidden).toBe(true);
  });

  it("a ready card asks Coach to open the match player over the page", async () => {
    await rt!.receive(msg("matchList", { matches: LIST }));
    tab()!.click();
    screen()!.querySelector<HTMLButtonElement>("[data-match=m1]")!.click();
    const watch = sent.find((m) => m.type === "watchMatch") as Extract<PageToCoach, { type: "watchMatch" }>;
    expect(watch).toMatchObject({ matchId: "m1", over: { x: expect.any(Number), width: expect.any(Number) } });
    screen()!.querySelector<HTMLButtonElement>("[data-match=m4]")!.click();
    expect(sent.filter((m) => m.type === "watchMatch")).toHaveLength(1);
  });

  it("closes when a round starts or the pointer locks", async () => {
    tab()!.click();
    expect(screen()!.hidden).toBe(false);
    setLock(true);
    expect(screen()!.hidden).toBe(true);
    expect(tab()!.classList.contains("on")).toBe(false);
    setLock(false);
    tab()!.click();
    document.body.classList.add("al-training-active");
    await flushAsync();
    expect(screen()!.hidden).toBe(true);
    tab()!.click(); // not during a round
    expect(screen()!.hidden).toBe(true);
    document.body.classList.remove("al-training-active");
    await flushAsync();
    tab()!.click();
    expect(screen()!.hidden).toBe(false);
    window.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape" }));
    expect(screen()!.hidden).toBe(true);
    expect(tab()!.classList.contains("on")).toBe(false);
  });

  it("does not render a matchList while closed (nothing heavy during a round)", async () => {
    tab()!.click();
    screen()!.querySelector<HTMLButtonElement>(".vc-rp-back")!.click();
    setLock(true);
    await rt!.receive(msg("matchList", { matches: LIST }));
    expect(screen()!.querySelectorAll(".vc-rp-card")).toHaveLength(0);
    setLock(false);
    tab()!.click();
    expect(screen()!.querySelectorAll(".vc-rp-card")).toHaveLength(6);
  });

  it("has an Import button that asks Coach for its picker and shows how the import went", async () => {
    tab()!.click();
    const files = screen()!.querySelector<HTMLButtonElement>(".vc-rp-import-files")!;
    files.click();
    expect(sent.filter((m) => m.type === "importReplays")).toMatchObject([{ pick: "files" }]);
    expect(files.disabled).toBe(true); // one import at a time
    const note = () => screen()!.querySelector(".vc-rp-import-note")!.textContent;
    expect(note()).toBe("Pick replays in the Coach window");
    await rt!.receive(msg("importStatus", { status: { state: "done", added: 2, duplicates: 1, rejected: 0, error: null } }));
    expect(note()).toBe("2 replays added · 1 already here");
    expect(files.disabled).toBe(false);
    screen()!.querySelector<HTMLButtonElement>(".vc-rp-import-folder")!.click();
    expect(sent.filter((m) => m.type === "importReplays").at(-1)).toMatchObject({ pick: "folder" });
  });

  it("rejects a bad matchList", async () => {
    await rt!.receive({ v: BRIDGE_PROTOCOL, id: "c-bad", type: "matchList", matches: [{ matchId: "" }] });
    expect(sent.find((m) => m.type === "ack" && m.id === "c-bad")).toMatchObject({ ok: false, error: expect.stringContaining("matches") });
  });
});

describe("import status text", () => {
  const st = (state: "picking" | "importing" | "done" | "canceled" | "failed", added = 0, duplicates = 0, rejected = 0, error: string | null = null) => ({ state, added, duplicates, rejected, error });
  it("says what happened in plain words", () => {
    expect(importText(null)).toBe("");
    expect(importText(st("canceled"))).toBe("");
    expect(importText(st("importing"))).toBe("Importing…");
    expect(importText(st("done", 1, 0, 2))).toBe("1 replay added · 2 skipped");
    expect(importText(st("done"))).toBe("No replays found");
    expect(importText(st("failed", 0, 0, 0, "nope"))).toBe("nope");
  });
});

describe("a page that draws Replays itself (window.__aimReplays)", () => {
  const sent: PageToCoach[] = [];
  let rt: Runtime | undefined;
  let connectedNow = true;
  const send = (json: string) => { sent.push(PageToCoach.parse(JSON.parse(json))); return true; };
  const flushAsync = () => new Promise((r) => setTimeout(r, 0));
  const msg = (type: string, extra: Record<string, unknown> = {}, id = `c-${type}`) => CoachToPage.parse({ ...extra, v: BRIDGE_PROTOCOL, id, type });
  const w = window as unknown as Record<string, unknown>;
  function fakeHost() {
    const h = {
      version: 1, source: null as ReplaysSource | null, lists: [] as unknown[], statuses: [] as unknown[], offs: 0, closes: 0,
      connect(s: ReplaysSource) { h.source = s; return () => { h.offs++; h.source = null; }; },
      setMatches(l: unknown) { h.lists.push(l); },
      setImportStatus(s: unknown) { h.statuses.push(s); },
      close() { h.closes++; },
    };
    return h;
  }
  beforeEach(async () => {
    rt?.dispose();
    rt = undefined;
    sent.length = 0;
    connectedNow = true;
    delete w.__aimReplays;
    installGame();
  });
  afterEach(() => { rt?.dispose(); rt = undefined; delete w.__aimReplays; });
  const start = async () => { rt = createRuntime({ send, connected: () => connectedNow }); await flushAsync(); };

  it("adds no band of its own, connects as the page's replay source and feeds it", async () => {
    const h = fakeHost();
    w.__aimReplays = h;
    await start();
    expect(document.querySelector(`[data-act="${REPLAYS_ACT}"]`)).toBeNull();
    expect(replaysHome.probe()).toMatchObject({ ok: true, detail: "the page's own Replays (main menu)" });
    expect(h.source).not.toBeNull();
    await rt!.receive(msg("matchList", { matches: LIST }));
    expect(h.lists.at(-1)).toEqual(LIST);
    h.source!.refresh();
    h.source!.watch("m1");
    h.source!.import("folder");
    h.source!.import("C:/evil" as never);
    expect(sent.filter((m) => ["replaysOpened", "watchMatch", "importReplays"].includes(m.type)).map((m) => m.type)).toEqual(["replaysOpened", "watchMatch", "importReplays"]);
    expect(sent.find((m) => m.type === "watchMatch")).toMatchObject({ matchId: "m1", over: { width: expect.any(Number) } });
    expect(sent.find((m) => m.type === "importReplays")).toMatchObject({ pick: "folder" });
    const status = { state: "done", added: 1, duplicates: 0, rejected: 0, error: null };
    await rt!.receive(msg("importStatus", { status }));
    expect(h.statuses).toEqual([status]);
    expect(h.source!.alive()).toBe(true);
    connectedNow = false; // Coach went away: the page shows its "Start Coach" state
    expect(h.source!.alive()).toBe(false);
    rt!.dispose();
    rt = undefined;
    expect(h.offs).toBe(1);
  });

  it("passes the page's watch mode on, and drops one it does not know", async () => {
    const h = fakeHost();
    w.__aimReplays = h;
    await start();
    for (const mode of ["mistakes", "fatal", "video"] as const) h.source!.watch("m1", mode);
    h.source!.watch("m1", "everything" as never);
    h.source!.watch("m1", { toString: () => "fatal" } as never);
    const watches = sent.filter((m) => m.type === "watchMatch") as (Extract<PageToCoach, { type: "watchMatch" }>)[];
    expect(watches.map((m) => m.mode)).toEqual(["mistakes", "fatal", "video", undefined, undefined]);
    expect(watches.every((m) => m.matchId === "m1" && !!m.over)).toBe(true);
    expect("mode" in watches[3]!).toBe(false);
  });

  it("connects to a host the page defines after the adapter started, with the last list", async () => {
    await start();
    await rt!.receive(msg("matchList", { matches: LIST }));
    expect(document.querySelector(`[data-act="${REPLAYS_ACT}"]`)).not.toBeNull();
    const h = fakeHost();
    w.__aimReplays = h;
    document.body.append(document.createElement("div")); // any page mutation
    await flushAsync();
    expect(h.source).not.toBeNull();
    expect(h.lists).toEqual([LIST]);
    ensureRow();
    expect(document.querySelector(`[data-act="${REPLAYS_ACT}"]`)).toBeNull(); // ours steps aside
  });

  it("passes the reading progress on, also to a host that comes later, and not to one from before it", async () => {
    const progress = { total: 5, ready: 2, failed: 0, jobs: [{ id: "j1", matchId: null, name: "a.vrf", playedAt: null, stage: "reading", reason: null }] };
    w.__aimReplays = fakeHost(); // has no setProgress
    await start();
    await rt!.receive(msg("replayProgress", { progress }));
    expect(sent.find((m) => m.type === "ack" && m.id === "c-replayProgress")).toMatchObject({ ok: true });
    const got: unknown[] = [];
    w.__aimReplays = { ...fakeHost(), setProgress: (p: unknown) => got.push(p) };
    rt!.dispose();
    await start();
    await rt!.receive(msg("replayProgress", { progress }));
    expect(got).toEqual([progress]);
    await rt!.receive({ v: 1, id: "bad", type: "replayProgress", progress: { total: 1 } });
    expect(got).toHaveLength(1);
  });

  it("ignores a host of another version or shape, and never throws from a broken one", async () => {
    w.__aimReplays = { version: 2, connect() {}, setMatches() {}, setImportStatus() {}, close() {} };
    expect(nativeReplays()).toBeNull();
    w.__aimReplays = { version: 1, connect: 1 };
    expect(nativeReplays()).toBeNull();
    const boom = () => { throw new Error("page bug"); };
    w.__aimReplays = { version: 1, connect: boom, setMatches: boom, setImportStatus: boom, close: boom };
    await start();
    await rt!.receive(msg("matchList", { matches: LIST }));
    expect(sent.find((m) => m.type === "ack" && m.id === "c-matchList")).toMatchObject({ ok: true });
    nativeReplays()!.close();
  });
});
