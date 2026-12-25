// @vitest-environment happy-dom
import { afterEach, describe, expect, it, vi } from "vitest";
import { foreignModal, mountBackNav, probe, registerBack, topLevel } from "../src/hooks/back-nav.js";

const press = (opts: KeyboardEventInit = {}, target: EventTarget = document.body) => {
  const e = new KeyboardEvent("keydown", { key: "Escape", bubbles: true, cancelable: true, ...opts });
  target.dispatchEvent(e);
  return e;
};

const cleanup: (() => void)[] = [];
afterEach(() => {
  cleanup.splice(0).reverse().forEach((f) => f());
  document.body.replaceChildren();
  document.body.className = "";
});

describe("back navigation (Esc = one step back)", () => {
  it("probes ok and does nothing without a level (openVaim's own Esc runs)", () => {
    expect(probe().ok).toBe(true);
    cleanup.push(mountBackNav());
    const seen = vi.fn();
    window.addEventListener("keydown", seen);
    cleanup.push(() => window.removeEventListener("keydown", seen));
    expect(press().defaultPrevented).toBe(false);
    expect(seen).toHaveBeenCalledTimes(1);
  });

  it("steps back through the topmost active level only, before openVaim's listeners see the key", () => {
    cleanup.push(mountBackNav());
    const lower = { id: "lower", active: () => true, back: vi.fn() };
    let upperOn = true;
    const upper = { id: "upper", active: () => upperOn, back: vi.fn(() => { upperOn = false; }) };
    cleanup.push(registerBack(lower), registerBack(upper));
    const game = vi.fn();
    window.addEventListener("keydown", game);
    cleanup.push(() => window.removeEventListener("keydown", game));
    expect(topLevel()?.id).toBe("upper");
    expect(press().defaultPrevented).toBe(true);
    expect(upper.back).toHaveBeenCalledTimes(1);
    expect(lower.back).not.toHaveBeenCalled();
    expect(game).not.toHaveBeenCalled();
    window.dispatchEvent(new KeyboardEvent("keyup", { key: "Escape" }));
    press();
    expect(lower.back).toHaveBeenCalledTimes(1);
  });

  it("a held Esc (key repeat) steps back once", () => {
    cleanup.push(mountBackNav());
    const back = vi.fn();
    cleanup.push(registerBack({ id: "a", active: () => true, back }));
    press();
    press({ repeat: true });
    press({ repeat: true });
    expect(back).toHaveBeenCalledTimes(1);
    window.dispatchEvent(new KeyboardEvent("keyup", { key: "Escape" }));
    press();
    expect(back).toHaveBeenCalledTimes(2);
  });

  it("leaves Esc alone in a round, under an openVaim dialog, in a field with text, and with modifiers", () => {
    cleanup.push(mountBackNav());
    const back = vi.fn();
    cleanup.push(registerBack({ id: "a", active: () => true, back }));
    document.body.classList.add("al-training-active");
    expect(press().defaultPrevented).toBe(false);
    document.body.classList.remove("al-training-active");

    const shade = document.createElement("div");
    shade.className = "es-tool-shade";
    shade.innerHTML = '<section role="dialog"></section>';
    document.body.append(shade);
    expect(foreignModal()).toBe(true);
    expect(press().defaultPrevented).toBe(false);
    shade.remove();
    // our own dialogs don't count
    const mine = document.createElement("div");
    mine.id = "vc-thing";
    mine.innerHTML = '<div role="dialog"></div>';
    document.body.append(mine);
    expect(foreignModal()).toBe(false);

    const input = document.createElement("input");
    input.value = "abc";
    document.body.append(input);
    expect(press({}, input).defaultPrevented).toBe(false);
    input.value = "";
    expect(press({}, input).defaultPrevented).toBe(true);
    window.dispatchEvent(new KeyboardEvent("keyup", { key: "Escape" }));
    expect(press({ ctrlKey: true }).defaultPrevented).toBe(false);
    expect(back).toHaveBeenCalledTimes(1);
  });

  it("a level that throws never blocks Esc; unmounting removes the listener", () => {
    const stop = mountBackNav();
    const off = registerBack({ id: "broken", active: () => { throw new Error("gone"); }, back: () => {} });
    expect(press().defaultPrevented).toBe(false);
    off();
    const back = vi.fn();
    const off2 = registerBack({ id: "a", active: () => true, back });
    stop();
    press();
    expect(back).not.toHaveBeenCalled();
    off2();
  });
});
