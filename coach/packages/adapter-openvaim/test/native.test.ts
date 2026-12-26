// @vitest-environment happy-dom
// Native v2 UI (a vAim build that draws Coach's look itself, marked <html data-vc-native>): the adapter adds no
// runtime look (skin, buy-menu skin, Collection overview, theme, fonts), leaves Esc to the page, and keeps the
// Coach button, panel and Replays working with a minimal style guard.
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { NATIVE_DETAIL, nativeCapsRule, nativeFontRule, nativeUi, watchNative } from "../src/hooks/native.js";
import { applySkin, dropSkin, skin, SKIN_STYLE_ID } from "../src/hooks/skin.js";
import { dropTheme, ensureTheme, THEME_STYLE_ID } from "../src/theme.js";
import { FONTS_STYLE_ID } from "@vaim-coach/ui-theme/fonts";
import { mountBackNav, probe as backProbe, registerBack } from "../src/hooks/back-nav.js";
import { mountCollectionOverview, probe as collectionProbe } from "../src/hooks/collection-overview.js";
import { CSS, NATIVE_CSS, STYLE_ID, ensureStyles } from "../src/ui/styles.js";
import { createPanel, EMPTY_STATE } from "../src/ui/panel-view.js";

const html = document.documentElement;
const native = (on: boolean) => { if (on) html.setAttribute("data-vc-native", "1"); else html.removeAttribute("data-vc-native"); };
const cleanup: (() => void)[] = [];

beforeEach(() => {
  document.head.replaceChildren();
  document.body.replaceChildren();
  for (const a of ["data-vc-coach", "data-vc-native", "data-vc-skin", "data-vc-motion"]) html.removeAttribute(a);
});
afterEach(() => { cleanup.splice(0).reverse().forEach((f) => f()); native(false); });

describe("native v2 UI detection", () => {
  it("reads the page's mark at the moment of use, never throws", () => {
    expect(nativeUi()).toBe(false);
    native(true);
    expect(nativeUi()).toBe(true);
    expect(nativeUi({ get documentElement() { throw new Error("gone"); } } as unknown as Document)).toBe(false);
  });
  it("scopes the font rule to Coach's surfaces (the page's own screens are untouched)", () => {
    expect(nativeFontRule(".vc-label", "--vc-font-cond", ".vc-cp,.vc-rp")).toBe(":is(#vc-g,.vc-cp,.vc-rp) :is(.vc-label){--es-head:var(--vc-font-cond)}");
    expect(nativeFontRule("", "--vc-font", ".vc-cp")).toBe(":is(#vc-g,.vc-cp){--es-head:var(--vc-font)}");
    // the page's letter-spacing:normal!important (no id weight) loses to one id-weight :is()
    expect(nativeFontRule(".vc-label", "--vc-font-cond", ".vc-cp", ".22em")).toBe(":is(#vc-g,.vc-cp) :is(.vc-label){--es-head:var(--vc-font-cond);letter-spacing:.22em!important}");
    expect(nativeCapsRule(".vc-btn", ".vc-cp")).toBe(":is(#vc-g,.vc-cp) :is(.vc-btn){text-transform:uppercase!important}");
  });
});

describe("a page that marks itself native after Coach started", () => {
  it("is noticed once, and Coach hands its look back (skin, theme, fonts; motion level kept)", async () => {
    document.body.innerHTML = `<div class="hall-root"></div>`;
    applySkin(true, "reduced");
    expect(document.getElementById(THEME_STYLE_ID)).not.toBeNull();
    const turned = vi.fn(() => { dropSkin(); dropTheme(); ensureStyles(); });
    cleanup.push(watchNative(turned));
    html.setAttribute("data-x", "1"); // other attributes: ignored
    await Promise.resolve();
    expect(turned).not.toHaveBeenCalled();
    native(true);
    await Promise.resolve();
    expect(turned).toHaveBeenCalledTimes(1);
    for (const id of [SKIN_STYLE_ID, THEME_STYLE_ID, FONTS_STYLE_ID]) expect(document.getElementById(id)).toBeNull();
    expect(html.hasAttribute("data-vc-skin")).toBe(false);
    expect(html.getAttribute("data-vc-motion")).toBe("reduced");
    expect(document.getElementById(STYLE_ID)?.textContent).toBe(NATIVE_CSS);
    html.removeAttribute("data-x");
  });
  it("does not watch a page that is native already", () => {
    native(true);
    const turned = vi.fn();
    watchNative(turned)();
    expect(turned).not.toHaveBeenCalled();
  });
});

describe("theme, fonts and skin on a native page", () => {
  it("loads neither the theme nor the fonts twice", () => {
    native(true);
    ensureTheme();
    expect(document.getElementById(THEME_STYLE_ID)).toBeNull();
    expect(document.getElementById(FONTS_STYLE_ID)).toBeNull();
    native(false);
    ensureTheme();
    expect(document.getElementById(THEME_STYLE_ID)).not.toBeNull();
    expect(document.getElementById(FONTS_STYLE_ID)).not.toBeNull();
  });
  it("injects no runtime skin (lobby, screens, Collection, buy menu, intro) but carries Coach's motion level", () => {
    document.body.innerHTML = `<div class="hall-root"></div>`;
    native(true);
    applySkin(true, "reduced");
    expect(document.getElementById(SKIN_STYLE_ID)).toBeNull();
    expect(html.hasAttribute("data-vc-skin")).toBe(false);
    expect(html.getAttribute("data-vc-motion")).toBe("reduced");
    applySkin(false, "full");
    expect(html.hasAttribute("data-vc-motion")).toBe(false);
  });
  it("drops a skin that was added before the page turned native", () => {
    document.body.innerHTML = `<div class="hall-root"></div>`;
    applySkin(true, "full");
    expect(document.getElementById(SKIN_STYLE_ID)).not.toBeNull();
    native(true);
    applySkin(true, "full");
    expect(document.getElementById(SKIN_STYLE_ID)).toBeNull();
    expect(html.hasAttribute("data-vc-skin")).toBe(false);
  });
  it("probes say so: skin ok (setSkin still acks), Collection overview and back-nav off", () => {
    native(true);
    expect(skin.probe()).toEqual({ ok: true, detail: expect.stringContaining(NATIVE_DETAIL) });
    expect(collectionProbe()).toEqual({ ok: false, detail: expect.stringContaining(NATIVE_DETAIL) });
    expect(backProbe()).toEqual({ ok: false, detail: expect.stringContaining(NATIVE_DETAIL) });
    expect(NATIVE_DETAIL).toBe("native v2 UI");
  });
});

describe("Esc and the Collection overview on a native page", () => {
  it("leaves Esc to the page even with an active Coach level", () => {
    cleanup.push(mountBackNav());
    const back = vi.fn();
    cleanup.push(registerBack({ id: "x", active: () => true, back }));
    native(true);
    const e = new KeyboardEvent("keydown", { key: "Escape", bubbles: true, cancelable: true });
    document.body.dispatchEvent(e);
    expect(e.defaultPrevented).toBe(false);
    expect(back).not.toHaveBeenCalled();
    native(false);
    document.body.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", bubbles: true, cancelable: true }));
    expect(back).toHaveBeenCalledTimes(1);
  });
  it("never builds the overview over the page's own Collection", () => {
    const open = vi.fn();
    (window as unknown as Record<string, unknown>).__aimOpenCollection = open;
    cleanup.push(() => { delete (window as unknown as Record<string, unknown>).__aimOpenCollection; });
    html.setAttribute("data-vc-skin", "");
    document.body.innerHTML = `<section class="es-col"><div class="es-col-tabs"><button data-weapon="vandal">Vandal</button></div></section>`;
    native(true);
    let stop = mountCollectionOverview(() => true);
    expect(open).not.toHaveBeenCalled(); // no scan of the page's weapons, no overview
    expect(document.querySelector(".vc-cov")).toBeNull();
    stop();
    native(false); // control: the same page without the mark is scanned for the overview
    stop = mountCollectionOverview(() => true);
    cleanup.push(stop);
    expect(open).toHaveBeenCalled();
  });
});

describe("Coach styles on a native page", () => {
  it("uses the minimal guard: font variables, letter-spacing and button caps on Coach's surfaces only", () => {
    expect(NATIVE_CSS.length).toBeLessThan(CSS.length);
    expect(NATIVE_CSS).toContain(":is(#vc-g,.vc-cp,.vc-rp,.vc-coach-btn){--es-head:var(--vc-font)}");
    expect(NATIVE_CSS).toContain(".vc-coach-label){text-transform:uppercase!important}");
    expect(NATIVE_CSS).not.toContain(":is(#vc-g,.vc-root)"); // no triple id-weight guard
    expect(NATIVE_CSS).toContain(":is(#vc-g,.vc-coach-btn){--es-head:var(--vc-font-cond);letter-spacing:.12em!important}");
    expect(NATIVE_CSS).not.toMatch(/font-family:var\(--vc-[\w-]+\)!important/);
    expect(CSS).toMatch(/font-family:var\(--vc-display\)!important/);
    // the panel's own look is the same on both
    expect(NATIVE_CSS).toContain(".vc-panel.vc-cp{");
    // the button: one of the bar's quiet items there, the slanted tab with its hover wipe only in the stock bar
    expect(NATIVE_CSS).toContain("height:42px");
    expect(NATIVE_CSS).not.toContain(".vc-coach-bg::before{content");
    expect(CSS).toContain(".vc-coach-btn .vc-coach-bg::before{content");
  });
  it("the Coach button drops the bar's own button class on a native page (that class hides its label there)", async () => {
    document.body.innerHTML = `<div class="hall-root"><header class="hall-topnav"><div class="hall-topnav-right"></div></header></div>`;
    const { ensureButton } = await import("../src/hooks/lobby-button.js");
    ensureButton();
    const btn = document.querySelector(".vc-coach-btn");
    expect(btn?.classList.contains("es-bar-btn")).toBe(true);
    native(true);
    html.setAttribute("data-vc-coach", "on");
    ensureButton();
    expect(btn?.classList.contains("es-bar-btn")).toBe(false);
    expect(document.querySelectorAll(".vc-coach-btn")).toHaveLength(1);
  });
  it("picks the variant per page and switches it if the page turns native later", () => {
    ensureStyles();
    expect(document.getElementById(STYLE_ID)?.textContent).toBe(CSS);
    native(true);
    ensureStyles();
    expect(document.querySelectorAll(`#${STYLE_ID}`)).toHaveLength(1);
    expect(document.getElementById(STYLE_ID)?.textContent).toBe(NATIVE_CSS);
  });
  it("the panel still opens and acts (the Coach panel is not part of the page's own UI)", () => {
    native(true);
    const actions: unknown[] = [];
    const panel = createPanel(document.body, (a) => actions.push(a));
    cleanup.push(() => panel.destroy());
    expect(document.getElementById(STYLE_ID)?.textContent).toBe(NATIVE_CSS);
    expect(document.getElementById(THEME_STYLE_ID)).toBeNull();
    panel.setState(EMPTY_STATE);
    expect(panel.toggle()).toBe(true);
    expect(panel.element.querySelector(".vc-cp-warm")).not.toBeNull();
  });
});
