// @vitest-environment happy-dom
/* eslint-disable @typescript-eslint/no-non-null-assertion -- test lookups on a known fixture */
import { afterEach, beforeEach, describe, expect, it, vi, type Mock } from "vitest";
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";
import { CATEGORIES, bezier, buildView, categoryOf, drawn, fly, mountCollectionOverview, probe, scan, tier } from "../src/hooks/collection-overview.js";
import { mountBackNav } from "../src/hooks/back-nav.js";

// A made-up openVaim Collection: one weapon at a time in body > section.es-col, re-rendered by open(id).
const GUNS: Record<string, { label: string; skins: string[]; equipped: string }> = {
  ghost: { label: "Ghost", skins: ["Ghost", "Smite Ghost"], equipped: "Smite Ghost" },
  vandal: { label: "Vandal", skins: ["Vandal", "Prime Vandal", "Rogue Vandal"], equipped: "Vandal" },
  melee: { label: "Melee", skins: ["Tactical Knife"], equipped: "Tactical Knife" },
  raygun: { label: "Ray Gun", skins: ["Ray Gun"], equipped: "Ray Gun" }, // a gun openVaim might add later
};

function fakeOpenVaim(withBuddies = true): { open: Mock<(id?: string) => void>; page: () => HTMLElement | null } {
  let page: HTMLElement | null = null;
  let current = "vandal";
  const render = () => {
    if (!page) return;
    const g = GUNS[current]!;
    page.replaceChildren();
    const head = document.createElement("div"); head.className = "es-col-head";
    const kicker = document.createElement("span"); kicker.className = "es-col-kicker"; kicker.textContent = "Collection";
    const p = document.createElement("p"); p.textContent = `${g.skins.length} skins · applied the next time you start a round`;
    head.append(kicker, p);
    const stage = document.createElement("div"); stage.className = "es-col-stage";
    const hero = document.createElement("img"); hero.className = "es-col-hero"; hero.setAttribute("src", `/aim-ui/collection/${current}--${g.equipped.toLowerCase().replace(/ /g, "-")}.webp`);
    stage.append(hero);
    const info = document.createElement("div"); info.className = "es-col-info";
    const b = document.createElement("b"); b.textContent = g.equipped; info.append(b);
    const tabs = document.createElement("div"); tabs.className = "es-col-tabs";
    for (const id of [...Object.keys(GUNS), ...(withBuddies ? ["buddies"] : [])]) {
      const t = document.createElement("button"); t.dataset.weapon = id; t.textContent = GUNS[id]?.label ?? "Buddies";
      if (id === current) t.className = "is-on";
      tabs.append(t);
    }
    const strip = document.createElement("div"); strip.className = "es-col-strip";
    const row = document.createElement("div"); row.className = "es-col-row";
    for (const name of g.skins) {
      const t = document.createElement("button"); t.className = "es-col-tile"; t.dataset.skin = name.toLowerCase().replace(/ /g, "-");
      const sp = document.createElement("span"); sp.textContent = name; t.append(sp); row.append(t);
    }
    strip.append(tabs, row);
    page.append(head, stage, info, strip);
  };
  const open = vi.fn<(id?: string) => void>((id?: string) => {
    if (id && GUNS[id]) current = id;
    if (page) delete page.dataset.view;
    if (id === "buddies") { if (!page) { page = document.createElement("section"); page.className = "es-col"; document.body.append(page); } page.dataset.view = "buddies"; page.replaceChildren(); return; }
    if (!page) { page = document.createElement("section"); page.className = "es-col"; document.body.append(page); }
    render();
  });
  (globalThis as unknown as Record<string, unknown>).__aimOpenCollection = open;
  return { open, page: () => page };
}

let stop: (() => void) | null = null;
beforeEach(() => {
  document.documentElement.setAttribute("data-vc-skin", "");
  document.documentElement.setAttribute("data-vc-motion", "off");
});
afterEach(() => {
  stop?.(); stop = null;
  document.body.replaceChildren();
  document.body.className = "";
  for (const a of ["data-vc-skin", "data-vc-motion", "data-vc-cov", "data-vc-col-pick", "data-vc-cov-inspect", "style"]) document.documentElement.removeAttribute(a);
  delete (globalThis as unknown as Record<string, unknown>).__aimOpenCollection;
});

describe("collection overview: reading openVaim", () => {
  it("probe needs openVaim's open()", () => {
    expect(probe().ok).toBe(false);
    fakeOpenVaim();
    expect(probe().ok).toBe(true);
  });

  it("scans every weapon tab openVaim renders (skin count, equipped name and render), never buddies", () => {
    const { open, page } = fakeOpenVaim();
    open();
    const data = scan(page()!, open);
    expect(data?.order).toEqual(["ghost", "vandal", "melee", "raygun"]);
    expect(data?.buddies).toBe(true);
    expect(data?.weapons.get("vandal")).toEqual({ id: "vandal", label: "Vandal", skins: 3, skin: "Vandal", src: "/aim-ui/collection/vandal--vandal.webp" });
    expect(data?.weapons.get("ghost")?.skin).toBe("Smite Ghost");
    expect(open).not.toHaveBeenCalledWith("buddies");
  });

  it("returns null when the page has no weapon tabs (openVaim changed): openVaim's page stays as it is", () => {
    const page = document.createElement("section");
    expect(scan(page, () => {})).toBeNull();
  });
});

describe("collection overview: the grid", () => {
  const data = () => {
    const { open, page } = fakeOpenVaim();
    open();
    return scan(page()!, open)!;
  };

  it("lays every VALORANT weapon out by buy-menu category; guns openVaim lacks are locked, unknown new guns still show", () => {
    const view = buildView(document, data(), () => {});
    expect([...view.querySelectorAll(".vc-cov-h")].map((h) => h.textContent)).toEqual([...CATEGORIES.map((c) => c.label), "More", "Buddies", "Loadout"]);
    const all = CATEGORIES.reduce((n, c) => n + c.weapons.length, 0);
    expect(all).toBe(21); // VALORANT's arsenal, Bandit and Warden included
    expect(view.querySelectorAll(".vc-cov-tile[data-weapon]").length).toBe(all + 1);
    expect(view.querySelectorAll("button.vc-cov-tile").length).toBe(4);
    const locked = view.querySelector<HTMLElement>('.vc-cov-tile[data-weapon="odin"]')!;
    expect(locked.tagName).toBe("DIV");
    expect(locked.getAttribute("aria-disabled")).toBe("true");
    expect(locked.title).toContain("not in openVaim yet");
    // columns fill top to bottom: each group grows by its tile count
    expect(view.querySelector<HTMLElement>(".vc-cov-group")!.style.getPropertyValue("--vc-n")).toBe("6");
    // right column: the buddies card (a button into openVaim's Buddies) and the loadout wheel (have / all)
    expect(view.querySelector(".vc-cov-card")?.getAttribute("data-weapon")).toBe("buddies");
    expect(view.querySelector(".vc-cov-wheel-mid")?.textContent).toBe("4/ 22");
    expect(view.querySelector<HTMLElement>(".vc-cov-wheel")!.style.getPropertyValue("--vc-wheel")).toMatch(/^conic-gradient\(/);
    expect(view.querySelector('.vc-cov-tile[data-weapon="raygun"] .vc-cov-name')?.textContent).toBe("Ray Gun");
  });

  it("shows the equipped render, skin name (when not the default) and skin count", () => {
    const view = buildView(document, data(), () => {});
    const ghost = view.querySelector('.vc-cov-tile[data-weapon="ghost"]')!;
    expect(ghost.querySelector("img")?.getAttribute("src")).toBe("/aim-ui/collection/ghost--smite-ghost.webp");
    expect(ghost.querySelector(".vc-cov-skin")?.textContent).toBe("Smite Ghost");
    expect(ghost.querySelector(".vc-cov-count")?.textContent).toBe("2");
    expect(view.querySelector('.vc-cov-tile[data-weapon="vandal"] .vc-cov-skin')).toBeNull();
    // footer edge label: "02 // Collection ▪ 4 weapons ▪ 7 finishes", then the tick ruler
    expect(view.querySelector(".vc-cov-meta")?.textContent).toBe("02Collection4 weapons7 finishes");
    expect(view.querySelector(".vc-cov-foot .vc-ruler")).not.toBeNull();
  });

  it("flags each gun by collection depth (finishes) and numbers it; locked guns get no flag", () => {
    expect([1, 2, 5, 10, 20, 55].map(tier)).toEqual([0, 1, 2, 3, 4, 4]);
    const view = buildView(document, data(), () => {});
    const vandal = view.querySelector<HTMLElement>('.vc-cov-tile[data-weapon="vandal"]')!;
    expect(vandal.dataset.tier).toBe("1");
    expect(vandal.querySelector(".vc-cov-flag")).not.toBeNull();
    expect(vandal.querySelector(".vc-cov-idx")?.textContent).toBe("16");
    expect(view.querySelector('.vc-cov-tile[data-weapon="odin"] .vc-cov-flag')).toBeNull();
    // the buddies card is the lobby's ready slot: a level hex on top of the chevron body
    expect(view.querySelector(".vc-cov-card .vc-hex")?.textContent).toBe("04");
    expect(["vandal", "odin", "marshal", "stinger", "melee", "raygun"].map(categoryOf)).toEqual(["Rifle", "Machine gun", "Sniper rifle", "SMG", "Melee", "Weapon"]);
  });

  it("puts openVaim's text in as text, never markup", () => {
    const d = data();
    d.weapons.get("vandal")!.skin = '<img src=x onerror="alert(1)">';
    const view = buildView(document, d, () => {});
    expect(view.querySelector('.vc-cov-tile[data-weapon="vandal"] .vc-cov-skin')?.textContent).toContain("<img");
    expect(view.querySelectorAll("img[onerror]").length).toBe(0);
    expect(readFileSync(join(dirname(fileURLToPath(import.meta.url)), "../src/hooks/collection-overview.ts"), "utf8")).not.toMatch(/innerHTML|insertAdjacentHTML|outerHTML/);
  });
});

describe("collection overview: mounted", () => {
  it("covers openVaim's page with the overview when Collection opens; a tile opens openVaim's own detail; back returns", () => {
    const { open, page } = fakeOpenVaim();
    stop = mountCollectionOverview(() => true);
    open();
    stop(); stop = mountCollectionOverview(() => true); // sync now (the page watcher runs in a microtask)
    const html = document.documentElement;
    expect(html.getAttribute("data-vc-cov")).toBe("overview");
    const root = document.getElementById("vc-cov")!;
    expect(root.dataset.mode).toBe("overview");
    root.querySelector<HTMLElement>('.vc-cov-tile[data-weapon="ghost"]')!.click();
    expect(open).toHaveBeenLastCalledWith("ghost");
    expect(html.getAttribute("data-vc-cov")).toBe("detail");
    expect(root.dataset.mode).toBe("detail");
    expect(root.querySelector(".vc-cov-view")).toBeNull(); // motion off: gone at once
    expect(html.style.getPropertyValue("--vc-col-weapon")).toBe('"Ghost"');
    page()!.querySelector<HTMLElement>(".es-col-kicker")!.click();
    expect(html.getAttribute("data-vc-cov")).toBe("overview");
    expect(root.querySelector(".vc-cov-view")).not.toBeNull();
    root.querySelector<HTMLElement>(".vc-cov-back")!.click(); // only visible in detail, harmless here
    expect(html.getAttribute("data-vc-cov")).toBe("overview");
  });

  it("goes away with openVaim's page, and stays off without the skin, in rounds and in the pause dialog", async () => {
    const { open, page } = fakeOpenVaim();
    open();
    let skin = false;
    stop = mountCollectionOverview(() => skin);
    expect(document.getElementById("vc-cov")).toBeNull();
    skin = true;
    document.body.classList.add("al-training-active");
    stop(); stop = mountCollectionOverview(() => skin);
    expect(document.getElementById("vc-cov")).toBeNull();
    document.body.classList.remove("al-training-active");
    stop(); stop = mountCollectionOverview(() => skin);
    expect(document.getElementById("vc-cov")).not.toBeNull();
    page()!.remove();
    await new Promise((r) => setTimeout(r, 0));
    expect(document.getElementById("vc-cov")).toBeNull();
    expect(document.documentElement.hasAttribute("data-vc-cov")).toBe(false);
    // the in-round copy lives in a <dialog>, not straight under body
    const dialog = document.createElement("dialog");
    const inner = document.createElement("section"); inner.className = "es-col";
    dialog.append(inner); document.body.append(dialog);
    stop(); stop = mountCollectionOverview(() => true);
    expect(document.getElementById("vc-cov")).toBeNull();
  });

  it("a failure while switching leaves openVaim's own page showing", () => {
    const { open } = fakeOpenVaim();
    open();
    document.documentElement.setAttribute("data-vc-motion", "full");
    const animate = vi.fn(() => { throw new Error("no animations here"); });
    (HTMLElement.prototype as unknown as Record<string, unknown>).animate = animate;
    const warn = vi.spyOn(console, "warn").mockImplementation(() => {});
    try {
      stop = mountCollectionOverview(() => true);
      document.querySelector<HTMLElement>('#vc-cov .vc-cov-tile[data-weapon="vandal"]')!.click();
      expect(open).toHaveBeenLastCalledWith("vandal");
      expect(document.documentElement.hasAttribute("data-vc-cov")).toBe(false);
      expect(document.getElementById("vc-cov")).toBeNull();
    } finally {
      delete (HTMLElement.prototype as unknown as Record<string, unknown>).animate;
      warn.mockRestore();
    }
  });

  it("remembers the kind of pick (variant colour, skin, weapon) for the detail's motion", () => {
    const { open, page } = fakeOpenVaim();
    open();
    stop = mountCollectionOverview(() => true);
    const html = document.documentElement;
    const sw = document.createElement("div"); sw.className = "es-col-swatches";
    const b = document.createElement("button"); b.style.setProperty("--sw", "#f2c200"); sw.append(b);
    page()!.append(sw);
    b.click();
    expect(html.getAttribute("data-vc-col-pick")).toBe("variant");
    expect(html.style.getPropertyValue("--vc-col-pick")).toBe("#f2c200");
    page()!.querySelector<HTMLElement>(".es-col-tabs button")!.click();
    expect(html.getAttribute("data-vc-col-pick")).toBe("weapon");
  });
});

describe("collection overview: detail chrome", () => {
  const detail = (weapon = "vandal") => {
    const f = fakeOpenVaim();
    f.open();
    stop = mountCollectionOverview(() => true);
    document.querySelector<HTMLElement>(`#vc-cov .vc-cov-tile[data-weapon="${weapon}"]`)!.click();
    return { ...f, root: document.getElementById("vc-cov")! };
  };

  it("shows VALORANT's bar: back arrow, the weapon, SKINS / BUDDIES; BUDDIES opens openVaim's buddies, SKINS the gun again", () => {
    const { open, root } = detail("ghost");
    expect(root.querySelector(".vc-cov-where")?.textContent).toBe("Ghost");
    const tabs = [...root.querySelectorAll<HTMLElement>(".vc-cov-tab")];
    expect(tabs.map((t) => [t.textContent, t.classList.contains("is-on")])).toEqual([["Skins", true], ["Buddies", false]]);
    tabs[1]!.click();
    expect(open).toHaveBeenLastCalledWith("buddies");
    expect(root.querySelector(".vc-cov-where")?.textContent).toBe("Buddies");
    expect(tabs[1]!.classList.contains("is-on")).toBe(true);
    tabs[0]!.click();
    expect(open).toHaveBeenLastCalledWith("ghost");
    expect(tabs[0]!.classList.contains("is-on")).toBe(true);
  });

  it("searches the skin grid from a style of its own (openVaim's tiles are never touched), and clears per weapon", () => {
    const { page, root } = detail("vandal");
    const input = root.querySelector<HTMLInputElement>(".vc-cov-q")!;
    input.value = "prime";
    input.dispatchEvent(new Event("input"));
    const css = document.getElementById("vc-cov-filter")?.textContent ?? "";
    expect(css).toContain('.es-col-tile:not([data-skin="prime-vandal"],[data-buddy="prime-vandal"]){display:none!important}');
    expect(page()!.querySelector<HTMLElement>(".es-col-tile")!.getAttribute("style")).toBeNull();
    input.value = "zzz";
    input.dispatchEvent(new Event("input"));
    expect(root.hasAttribute("data-empty")).toBe(true);
    // Esc in a field with text clears it and goes no further
    const esc = new KeyboardEvent("keydown", { key: "Escape", bubbles: true, cancelable: true });
    input.dispatchEvent(esc);
    expect(input.value).toBe("");
    expect(document.getElementById("vc-cov-filter")).toBeNull();
    expect(document.documentElement.getAttribute("data-vc-cov")).toBe("detail");
  });

  it("labels the stage: kicker (index, category, finishes), chips (category, variants, equipped)", () => {
    const { root } = detail("vandal");
    expect(root.querySelector(".vc-cov-kick")?.textContent).toBe("16Rifle3 finishesF to inspect");
    expect([...root.querySelectorAll(".vc-cov-chips .vc-chip")].map((c) => c.textContent)).toEqual(["Rifle", "Base"]);
    expect(root.querySelector(".vc-cov-inspect")).not.toBeNull();
  });

  it("F toggles inspect; Esc leaves inspect first, then the detail; never while typing in the search", () => {
    const stopNav = mountBackNav();
    try {
      const { root } = detail("vandal");
      const html = document.documentElement;
      const key = (k: string, target: EventTarget = document.body) => { const e = new KeyboardEvent("keydown", { key: k, bubbles: true, cancelable: true }); target.dispatchEvent(e); return e; };
      key("f");
      expect(html.hasAttribute("data-vc-cov-inspect")).toBe(true);
      expect(root.querySelector(".vc-cov-inspect")?.getAttribute("aria-pressed")).toBe("true");
      key("Escape");
      expect(html.hasAttribute("data-vc-cov-inspect")).toBe(false);
      expect(html.getAttribute("data-vc-cov")).toBe("detail");
      key("f", root.querySelector(".vc-cov-q")!);
      expect(html.hasAttribute("data-vc-cov-inspect")).toBe(false);
      root.querySelector<HTMLElement>(".vc-cov-inspect")!.click();
      expect(html.hasAttribute("data-vc-cov-inspect")).toBe(true);
      key("Escape");
      key("Escape");
      expect(html.getAttribute("data-vc-cov")).toBe("overview");
      expect(html.hasAttribute("data-vc-cov-inspect")).toBe(false);
    } finally { stopNav(); }
  });

  it("the shuffle cell (left of the first skin) shows a random other skin through openVaim's own tile", () => {
    const { page } = detail("vandal");
    const row = page()!.querySelector<HTMLElement>(".es-col-row")!;
    const tiles = [...row.querySelectorAll<HTMLElement>(".es-col-tile")];
    const picked = vi.fn();
    tiles.forEach((t) => t.addEventListener("click", picked));
    tiles[0]!.getBoundingClientRect = () => ({ left: 100, top: 10, right: 160, bottom: 70, width: 60, height: 60, x: 100, y: 10, toJSON: () => ({}) });
    row.dispatchEvent(new MouseEvent("click", { bubbles: true, clientX: 40, clientY: 40 }));
    expect(picked).toHaveBeenCalledTimes(1);
    row.dispatchEvent(new MouseEvent("click", { bubbles: true, clientX: 40, clientY: 200 })); // below the cell: nothing
    expect(picked).toHaveBeenCalledTimes(1);
  });

  it("Esc in the detail returns to the overview (openVaim's own Esc would close Collection); on the overview Esc is openVaim's", () => {
    const stopNav = mountBackNav();
    try {
      const { root } = detail("ghost");
      const html = document.documentElement;
      const closed = vi.fn();
      window.addEventListener("keydown", closed); // stands in for openVaim's Collection close (bubble phase on window)
      const press = (repeat = false) => { const e = new KeyboardEvent("keydown", { key: "Escape", bubbles: true, cancelable: true, repeat }); document.body.dispatchEvent(e); return e; };
      const first = press();
      expect(first.defaultPrevented).toBe(true);
      expect(html.getAttribute("data-vc-cov")).toBe("overview");
      expect(root.dataset.mode).toBe("overview");
      expect(closed).not.toHaveBeenCalled();
      // holding Esc doesn't run on through openVaim's close
      expect(press(true).defaultPrevented).toBe(true);
      expect(closed).not.toHaveBeenCalled();
      window.dispatchEvent(new KeyboardEvent("keyup", { key: "Escape" }));
      // overview: Esc belongs to openVaim (it closes Collection and restores the tab you came from)
      expect(press().defaultPrevented).toBe(false);
      expect(closed).toHaveBeenCalledTimes(1);
      window.removeEventListener("keydown", closed);
    } finally { stopNav(); }
  });
});

describe("collection overview: the shared-element flight", () => {
  const box = (left: number, top: number, width: number, height: number) => ({ left, top, width, height, right: left + width, bottom: top + height, x: left, y: top, toJSON: () => ({}) }) as DOMRect;

  it("finds where an <img> draws its picture (object-fit: contain), before and after it has loaded", () => {
    const img = document.createElement("img");
    document.body.append(img);
    img.getBoundingClientRect = () => box(100, 50, 400, 300);
    expect(drawn(img, 2)).toEqual({ left: 100, top: 100, width: 400, height: 200 });
    Object.defineProperty(img, "naturalWidth", { value: 300 });
    Object.defineProperty(img, "naturalHeight", { value: 300 });
    expect(drawn(img, 2)).toEqual({ left: 150, top: 50, width: 300, height: 300 });
    img.getBoundingClientRect = () => box(0, 0, 0, 0);
    expect(drawn(img)).toBeNull();
  });

  it("eases like CSS cubic-bezier", () => {
    const e = bezier(0.65, 0, 0.2, 1);
    expect(e(0)).toBe(0);
    expect(e(1)).toBe(1);
    expect(e(0.5)).toBeGreaterThan(0.5);
    const lin = bezier(0.25, 0.25, 0.75, 0.75);
    expect(lin(0.3)).toBeCloseTo(0.3, 3);
  });

  it("tracks a moving destination every frame and lands exactly on it; the real picture shows in the frame the flyer goes", () => {
    const frames: FrameRequestCallback[] = [];
    const raf = vi.spyOn(window, "requestAnimationFrame").mockImplementation((cb) => { frames.push(cb); return frames.length; });
    let now = 0;
    const perf = vi.spyOn(performance, "now").mockImplementation(() => now);
    try {
      let target = { left: 600, top: 400, width: 200, height: 80 };
      const landed: (string | null)[] = [];
      fly(document, {
        src: "/a.webp", toSrc: "/b.webp", from: { left: 100, top: 100, width: 800, height: 320 }, ms: 500, shadow: "out",
        to: () => target,
        land: () => landed.push(document.querySelector(".vc-cov-ghost") ? "ghost still there" : null),
      });
      const g = document.querySelector<HTMLElement>(".vc-cov-ghost")!;
      expect(g.style.width).toBe("800px"); // laid out at the bigger box: sharp all the way
      expect(g.querySelectorAll("img").length).toBe(3); // shadow layer, picture, the destination's picture fading in
      const run = (t: number) => { now = t; const cb = frames.shift(); cb?.(t); };
      run(250);
      target = { left: 610, top: 420, width: 210, height: 84 }; // the tile moved (layout, hover, scroll)
      run(400);
      expect(g.style.transform).toMatch(/^translate\(/);
      run(500);
      expect(landed).toEqual(["ghost still there"]); // land() runs first, then the flyer goes, same frame
      expect(g.isConnected).toBe(false);
      expect(g.style.transform).toBe("translate(610px,420px) scale(0.2625)"); // exactly the destination box
    } finally { raf.mockRestore(); perf.mockRestore(); }
  });
});
