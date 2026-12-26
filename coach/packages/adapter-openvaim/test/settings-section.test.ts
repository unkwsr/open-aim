// @vitest-environment happy-dom
// @vitest-environment-options { "url": "http://localhost:8000/aim" }
/* eslint-disable @typescript-eslint/no-non-null-assertion -- test lookups on a screen we just built */
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { type AiConnectResult, AiConnectState, BRIDGE_PROTOCOL, CoachToPage, PageToCoach } from "@vaim-coach/contracts";
import { createRuntime, type Runtime } from "../src/runtime.js";
import { resetSettingsSection, settingsSection, targetStatus, tunnelSetup } from "../src/hooks/settings-section.js";
import { checkCoachToPage } from "../src/validate.js";
import { installGame } from "./fixtures/game.js";

/** Made-up Settings › General, shaped like openVaim's: Vue-scoped rows, the Interface section last. */
const SETTINGS = `<div class="hall-dialog" data-v-7a1b2c>
  <div class="hall-settings-list" data-v-7a1b2c>
    <h3 class="hall-dialog-section" data-v-7a1b2c>Minimap</h3>
    <div class="hall-field hall-choice" data-setting="minimapBots" data-v-7a1b2c><span class="hall-field-text"><b>Pre-aim aids</b></span></div>
    <h3 class="hall-dialog-section" data-v-7a1b2c>Interface</h3>
    <div class="hall-field hall-choice" data-setting="textReadability" data-v-7a1b2c><span class="hall-field-text"><b>Text readability</b></span><div class="hall-choice-options"><button>Enhanced</button></div></div>
  </div>
</div>`;

const sent: PageToCoach[] = [];
let rt: Runtime;
const send = (json: string) => { sent.push(PageToCoach.parse(JSON.parse(json))); return true; };
const tick = () => new Promise((r) => setTimeout(r, 30));
const state = (over: Partial<AiConnectState> = {}): AiConnectState => AiConnectState.parse({
  clients: [
    { client: "claude-desktop", installed: true, connected: false },
    { client: "claude-code", installed: false, connected: false },
    { client: "codex", installed: false, connected: false },
  ],
  command: { command: "C:\\Program Files\\vaim-coach\\vaim-coach.exe", args: ["C:\\Program Files\\vaim-coach\\resources\\app.asar.unpacked\\dist\\mcp.mjs"], env: { ELECTRON_RUN_AS_NODE: "1" } },
  ask: "What should I improve in my aim? Build me a drill for it.",
  ...over,
});
const connectState = (s: AiConnectState, id = "c-state") => CoachToPage.parse({ v: BRIDGE_PROTOCOL, id, type: "connectState", state: s });
const connectResult = (requestId: string, result: AiConnectResult, id = "c-res") => CoachToPage.parse({ v: BRIDGE_PROTOCOL, id, type: "connectResult", requestId, result });
const block = () => document.querySelector<HTMLElement>(".vc-ai-settings");
const btn = (k: string) => block()!.querySelector<HTMLButtonElement>(`button[data-vc-ai="${k}"]`)!;
const status = () => block()!.querySelector(".vc-ai-status")!.textContent;
const settingsList = () => document.querySelector(".hall-settings-list")!;

beforeEach(async () => {
  rt?.dispose();
  resetSettingsSection();
  sent.length = 0;
  installGame();
  rt = createRuntime({ send });
  await tick();
});
afterEach(() => { vi.restoreAllMocks(); });

describe("Settings › General: AI coach block", () => {
  it("lands at the bottom of General (after Text readability), with the game's row look and Vue scope, and asks Coach for state", async () => {
    expect(block()).toBeNull();
    expect(settingsSection.probe()).toMatchObject({ ok: true, detail: expect.stringContaining("not open") });
    document.body.insertAdjacentHTML("beforeend", SETTINGS);
    await tick();
    const b = block()!;
    expect(b.parentElement).toBe(settingsList());
    expect(settingsList().lastElementChild).toBe(b);
    expect(b.previousElementSibling?.getAttribute("data-setting")).toBe("textReadability");
    expect(b.querySelector("h3.hall-dialog-section")?.textContent).toBe("AI coach");
    expect(b.querySelectorAll(".hall-field.hall-choice .hall-field-text b")).toHaveLength(2);
    expect([...b.querySelectorAll("*")].every((el) => el.hasAttribute("data-v-7a1b2c"))).toBe(true);
    expect(document.querySelectorAll(".hall-tab").length).toBe(1); // no new tab
    expect(sent.filter((m) => m.type === "settingsOpened")).toHaveLength(1);
    expect(settingsSection.probe()).toMatchObject({ ok: true, detail: expect.stringContaining("AI coach block") });

    await rt.receive(connectState(state()));
    expect(sent.find((m) => m.type === "ack" && m.id === "c-state")).toMatchObject({ ok: true });
    expect(status()).toBe("Claude: not connected · ChatGPT: not installed");
    expect(btn("claude").textContent).toBe("Connect Claude");
  });

  it("comes back after the game repaints Settings, and stays last when an add-on row is appended", async () => {
    document.body.insertAdjacentHTML("beforeend", SETTINGS);
    await tick();
    document.querySelector(".hall-dialog")!.remove();
    document.body.insertAdjacentHTML("beforeend", SETTINGS);
    await tick();
    expect(document.querySelectorAll(".vc-ai-settings")).toHaveLength(1);
    expect(sent.filter((m) => m.type === "settingsOpened")).toHaveLength(2);
    const extra = Object.assign(document.createElement("div"), { className: "hall-field aim-discord-row" });
    settingsList().append(extra);
    await tick();
    expect(settingsList().lastElementChild).toBe(block());
  });

  it("Connect ChatGPT: posts connectAi, waits, then shows what to do from the fresh state", async () => {
    document.body.insertAdjacentHTML("beforeend", SETTINGS);
    await tick();
    await rt.receive(connectState(state()));
    btn("chatgpt").click();
    expect(sent.filter((m) => m.type === "connectAi")).toEqual([expect.objectContaining({ type: "connectAi", target: "chatgpt" })]);
    expect(btn("chatgpt").textContent).toBe("Connecting ChatGPT…");
    expect(btn("claude").disabled).toBe(true);
    btn("claude").click(); // ignored while one runs
    expect(sent.filter((m) => m.type === "connectAi")).toHaveLength(1);

    const s = state();
    s.clients[2] = { client: "codex", installed: true, connected: true };
    await rt.receive(connectState(s, "c-2"));
    expect(btn("chatgpt").textContent).toBe("ChatGPT ✓");
    expect(btn("chatgpt").classList.contains("is-active")).toBe(true);
    expect(btn("claude").disabled).toBe(false);
    expect(status()).toMatch(/^ChatGPT connected\. Restart the ChatGPT app, then ask: "What should I improve/);
  });

  it("Connect: shows Coach's exact connectResult message for this request, kept through the fresh state; stale answers are ignored", async () => {
    document.body.insertAdjacentHTML("beforeend", SETTINGS);
    await tick();
    await rt.receive(connectState(state()));
    btn("chatgpt").click();
    const req = sent.find((m) => m.type === "connectAi")!;
    const msg = "The ChatGPT desktop app isn't installed on this PC. Install it (or the Codex CLI), then try again.";
    const result: AiConnectResult = { target: "chatgpt", ok: false, message: msg, clients: [{ client: "codex", status: "not_installed" }] };
    await rt.receive(connectResult("someone-else", result));
    expect(btn("chatgpt").textContent).toBe("Connecting ChatGPT…"); // not ours
    await rt.receive(connectResult(req.id, result));
    expect(status()).toBe(msg);
    expect(block()!.querySelector<HTMLElement>(".vc-ai-status")!.dataset.tone).toBe("warn");
    expect(btn("claude").disabled).toBe(false);
    await rt.receive(connectState(state(), "c-3"));
    expect(status()).toBe(msg);
    const acks = sent.filter((m) => m.type === "ack");
    expect(acks.every((a) => a.type === "ack" && a.ok)).toBe(true);

    btn("claude").click();
    const req2 = sent.filter((m) => m.type === "connectAi").at(-1)!;
    await rt.receive(connectResult(req2.id, { target: "claude", ok: true, message: "Claude Desktop connected. Restart Claude.", clients: [{ client: "claude-desktop", status: "added" }] }));
    expect(status()).toBe("Claude Desktop connected. Restart Claude.");
    expect(block()!.querySelector<HTMLElement>(".vc-ai-status")!.dataset.tone).toBe("ok");
  });

  it("Connect: without any answer, says so after 45 s", async () => {
    document.body.insertAdjacentHTML("beforeend", SETTINGS);
    await tick();
    await rt.receive(connectState(state()));
    vi.useFakeTimers();
    try {
      btn("claude").click();
      vi.advanceTimersByTime(44_000);
      expect(btn("claude").textContent).toBe("Connecting Claude…");
      vi.advanceTimersByTime(1_000);
      expect(status()).toBe("Coach didn't answer. Is it running?");
      expect(btn("claude").disabled).toBe(false);
    } finally {
      vi.useRealTimers();
    }
  });

  it("copies the prompt and the ChatGPT-web tunnel setup (paths only), with a fallback", async () => {
    const writeText = vi.fn(async () => undefined);
    Object.defineProperty(navigator, "clipboard", { configurable: true, value: { writeText } });
    document.body.insertAdjacentHTML("beforeend", SETTINGS);
    await tick();
    await rt.receive(connectState(state()));
    btn("prompt").click();
    await tick();
    expect(writeText).toHaveBeenLastCalledWith("What should I improve in my aim? Build me a drill for it.");
    expect(status()).toMatch(/Prompt copied/);
    btn("tunnel").click();
    await tick();
    const setup = (writeText.mock.calls.at(-1) as unknown as [string])[0];
    expect(setup).toContain("$env:ELECTRON_RUN_AS_NODE = '1'");
    expect(setup).toContain(`tunnel-client init --sample sample_mcp_stdio_local --profile vaim --tunnel-id <your tunnel id> --mcp-command '"C:\\Program Files\\vaim-coach\\vaim-coach.exe" "C:\\Program Files\\vaim-coach\\resources\\app.asar.unpacked\\dist\\mcp.mjs"'`);
    expect(setup).toContain("tunnel-client run --profile vaim");
    // the MCP child inherits tunnel-client's environment: the variable is set in the same script, before `run`
    const lines = setup.split("\n");
    const envAt = lines.indexOf("$env:ELECTRON_RUN_AS_NODE = '1'");
    expect(envAt).toBeGreaterThan(-1);
    expect(envAt).toBeLessThan(lines.indexOf("tunnel-client run --profile vaim"));
    expect(setup).not.toMatch(/sk-|Bearer/);

    Object.defineProperty(navigator, "clipboard", { configurable: true, value: { writeText: async () => { throw new Error("denied"); } } });
    const exec = vi.fn(() => true);
    Object.defineProperty(document, "execCommand", { configurable: true, value: exec });
    btn("prompt").click();
    await tick();
    expect(exec).toHaveBeenCalledWith("copy");
    expect(document.querySelector("textarea")).toBeNull();
  });

  it("no block during a round; the setup button is off without a command", async () => {
    document.body.classList.add("al-training-active");
    document.body.insertAdjacentHTML("beforeend", SETTINGS);
    await tick();
    expect(block()).toBeNull();
    document.body.classList.remove("al-training-active");
    document.body.append(document.createElement("i")); // any mutation
    await tick();
    await rt.receive(connectState(state({ command: null })));
    expect(btn("tunnel").disabled).toBe(true);
  });
});

describe("helpers and validation", () => {
  it("targetStatus and tunnelSetup", () => {
    expect(targetStatus(null, "claude")).toBe("unknown");
    expect(targetStatus(state(), "claude")).toBe("installed");
    expect(targetStatus(state(), "chatgpt")).toBe("not_installed");
    expect(tunnelSetup(state({ command: null }))).toBeNull();
    expect(tunnelSetup(state({ command: { command: "C:\\it's\\c.exe", args: [], env: {} } }))).toContain(`--mcp-command '"C:\\it''s\\c.exe"'`);
  });

  it("validate.ts accepts connectState and rejects a bad one", () => {
    expect(typeof checkCoachToPage(connectState(state()), BRIDGE_PROTOCOL)).toBe("object");
    expect(checkCoachToPage({ v: BRIDGE_PROTOCOL, id: "x", type: "connectState", state: { clients: "no", command: null, ask: "" } }, BRIDGE_PROTOCOL)).toBe("bad state");
    const r: AiConnectResult = { target: "claude", ok: true, message: "ok", clients: [] };
    expect(typeof checkCoachToPage(connectResult("p-1", r), BRIDGE_PROTOCOL)).toBe("object");
    expect(checkCoachToPage({ v: BRIDGE_PROTOCOL, id: "x", type: "connectResult", requestId: "", result: r }, BRIDGE_PROTOCOL)).toBe("bad requestId/result");
    expect(checkCoachToPage({ v: BRIDGE_PROTOCOL, id: "x", type: "connectResult", requestId: "p", result: { ...r, message: "x".repeat(401) } }, BRIDGE_PROTOCOL)).toBe("bad requestId/result");
    expect(checkCoachToPage({ v: BRIDGE_PROTOCOL, id: "x", type: "connectResult", requestId: "p", result: { ...r, target: "gemini" } }, BRIDGE_PROTOCOL)).toBe("bad requestId/result");
  });
});
