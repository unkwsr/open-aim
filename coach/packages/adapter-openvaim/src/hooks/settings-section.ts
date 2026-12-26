// Settings › General: a compact "AI coach" block at the bottom of openVaim's own General tab (not a tab of its own).
// It connects Claude or ChatGPT to Coach's MCP server in one click, shows which one is connected, and copies the
// ChatGPT-in-the-browser tunnel setup and an example prompt.
//
// Where: the General tab ends with the Interface section, whose last row is `.hall-field[data-setting="textReadability"]`
// (openVaim's settings search index: id textReadability, tab general, section Interface). openVaim's own add-on rows
// use the same anchor and look (app/discord-status-setting.js adds its row right after it; scope-zoom-setting.js and
// auto-equip-setting.js do the same on other rows): `hall-field hall-choice` with `.hall-field-text` (<b> + <small>)
// and `.hall-choice-options` buttons, carrying the anchor's Vue `data-v-*` scope attributes so the game's scoped
// styles apply. We append to the end of that list, after anything the game or its add-ons put there.
//
// openVaim re-renders Settings on tab switches; the shared page watcher (asleep while the pointer is locked) puts the
// block back in the same mutation callback. All text is set with textContent. No tokens ever pass through here.
import type { AiConnectResult, AiConnectState, AiConnectTarget } from "@vaim-coach/contracts";
import type { Hook } from "./types.js";
import { guard, ok, fail } from "./types.js";
import { watchPage } from "./page-watch.js";
import { inRound, isStudioPage } from "./page.js";

/** The last row of Settings › General. */
const ANCHOR = '.hall-field[data-setting="textReadability"]';
const BLOCK = "vc-ai-settings";
/** openVaim's home screen, where Settings opens from. */
const HOME = ".hall-root";
const STYLE_ID = "vc-ai-settings-style";
const CONNECT_TIMEOUT_MS = 45_000;
export const SETTINGS_ASK = "What should I improve in my aim? Build me a drill for it.";

const CSS = `
.${BLOCK}{display:contents}
html[data-vc-ai=off] .${BLOCK}{display:none}
.${BLOCK} .vc-ai-status{display:block;margin-top:4px;opacity:.85}
.${BLOCK} .vc-ai-status[data-tone=ok]{color:var(--vc-mint,#5fd3a5)}
.${BLOCK} .vc-ai-status[data-tone=warn]{color:var(--vc-coral,#ff4655)}
.${BLOCK} .hall-choice-options button[disabled]{opacity:.55;cursor:default}
`;

export interface SettingsHandlers {
  /** The section was (re)drawn on a freshly shown Settings screen: ask Coach for connectState. */
  shown(): void;
  /** Returns the connectAi message id, which Coach's connectResult carries back as requestId. */
  connect(target: AiConnectTarget): string | null;
}

let handlers: SettingsHandlers | null = null;
let state: AiConnectState | null = null;
let pending: AiConnectTarget | null = null;
/** The connectAi id we wait on (null when the runtime couldn't send it). */
let pendingId: string | null = null;
/** Line shown after a button press (copy, connect), until the next state. `kept`: Coach's own connect message, which
 *  the connectState that follows it doesn't clear. */
let note: { text: string; tone: "ok" | "warn" | ""; kept?: boolean } | null = null;
let block: HTMLElement | null = null;
let watching = false;

const safe = (fn: () => void) => { try { fn(); } catch { /* never into the game */ } };
const NAMES: Record<AiConnectTarget, string> = { claude: "Claude", chatgpt: "ChatGPT" };

/** Installed / connected for one target, from the per-client rows. */
export function targetStatus(s: AiConnectState | null, target: AiConnectTarget): "connected" | "installed" | "not_installed" | "unknown" {
  if (!s) return "unknown";
  const rows = s.clients.filter((c) => (target === "chatgpt" ? c.client === "codex" : c.client !== "codex"));
  if (rows.some((c) => c.connected)) return "connected";
  return rows.some((c) => c.installed) ? "installed" : "not_installed";
}

const psQuote = (s: string) => `'${s.replace(/'/g, "''")}'`;
const argQuote = (s: string) => `"${s}"`;

/** PowerShell lines for ChatGPT in the browser (OpenAI Secure MCP Tunnel). Paths only, no keys. Null without a command. */
export function tunnelSetup(s: AiConnectState | null): string | null {
  const c = s?.command;
  if (!c) return null;
  const env = Object.entries(c.env).map(([k, v]) => `$env:${k} = ${psQuote(v)}`);
  const mcp = [c.command, ...c.args].map(argQuote).join(" ");
  return [
    "# ChatGPT in the browser -> vAim Coach, through OpenAI's Secure MCP Tunnel.",
    "# 1. platform.openai.com/settings/organization/tunnels: create a tunnel, download tunnel-client,",
    "#    and set $env:CONTROL_PLANE_API_KEY to its runtime key in this PowerShell window.",
    `tunnel-client init --sample sample_mcp_stdio_local --profile vaim --tunnel-id <your tunnel id> --mcp-command ${psQuote(mcp)}`,
    "# tunnel-client starts the MCP command as its child, which inherits this window's environment: Coach's exe runs as Node.",
    ...env,
    "tunnel-client run --profile vaim",
    "# 2. chatgpt.com/plugins: + > Add custom MCP server > Connection: Tunnel > pick the tunnel.",
  ].join("\n");
}

/** Clipboard with the textarea fallback (no permission prompt in openVaim's window). */
export async function copyText(text: string): Promise<boolean> {
  try {
    if (navigator.clipboard?.writeText) {
      await navigator.clipboard.writeText(text);
      return true;
    }
  } catch { /* fall back */ }
  try {
    const ta = document.createElement("textarea");
    ta.value = text;
    ta.setAttribute("readonly", "");
    ta.style.cssText = "position:fixed;left:-9999px;top:0;opacity:0";
    document.body.append(ta);
    ta.select();
    const done = typeof document.execCommand === "function" && document.execCommand("copy");
    ta.remove();
    return !!done;
  } catch {
    return false;
  }
}

function ensureStyle(): void {
  if (document.getElementById(STYLE_ID)) return;
  const style = document.createElement("style");
  style.id = STYLE_ID;
  style.textContent = CSS;
  (document.head ?? document.documentElement).appendChild(style);
}

function row(label: string, hint: string, kind: string): HTMLElement {
  const r = document.createElement("div");
  r.className = "hall-field hall-choice";
  r.dataset.setting = `vcAi-${kind}`;
  const text = document.createElement("span");
  text.className = "hall-field-text";
  const b = document.createElement("b");
  b.textContent = label;
  const small = document.createElement("small");
  small.textContent = hint;
  text.append(b, small);
  const opts = document.createElement("div");
  opts.className = "hall-choice-options";
  opts.setAttribute("aria-label", label);
  r.append(text, opts);
  return r;
}

function button(label: string, data: string, onClick: () => void): HTMLButtonElement {
  const b = document.createElement("button");
  b.type = "button";
  b.dataset.vcAi = data;
  b.textContent = label;
  b.addEventListener("click", (e) => { e.stopPropagation(); safe(onClick); });
  return b;
}

async function copy(what: "prompt" | "tunnel"): Promise<void> {
  const text = what === "prompt" ? (state?.ask || SETTINGS_ASK) : tunnelSetup(state);
  if (!text) {
    note = { text: "Coach hasn't sent its connector path yet. Is Coach running?", tone: "warn" };
  } else {
    const done = await copyText(text);
    note = done
      ? { text: what === "prompt" ? "Prompt copied. Paste it into Claude or ChatGPT." : "Setup copied. Run it in PowerShell, then follow its two steps.", tone: "ok" }
      : { text: "Couldn't copy. Select and copy it from the Coach logs instead.", tone: "warn" };
  }
  render();
}

function build(scope: string[]): HTMLElement {
  const wrap = document.createElement("div");
  wrap.className = BLOCK;
  const head = document.createElement("h3");
  head.className = "hall-dialog-section";
  head.textContent = "AI coach";
  const connect = row("Connect an AI", "Then ask Claude or ChatGPT to analyze your last aim training and build you a drill for what you miss.", "connect");
  const status = document.createElement("small");
  status.className = "vc-ai-status";
  connect.querySelector(".hall-field-text")?.append(status);
  const opts = connect.querySelector(".hall-choice-options");
  for (const target of ["claude", "chatgpt"] as const) {
    opts?.append(button(`Connect ${NAMES[target]}`, target, () => {
      if (!handlers || pending) return;
      pending = target;
      note = { text: `Connecting ${NAMES[target]}…`, tone: "" };
      render();
      const id = handlers.connect(target);
      pendingId = id;
      setTimeout(() => {
        if (pending !== target || pendingId !== id) return; // Coach answered
        pending = null;
        pendingId = null;
        note = { text: "Coach didn't answer. Is it running?", tone: "warn" };
        render();
      }, CONNECT_TIMEOUT_MS);
    }));
  }
  const extras = row("ChatGPT in the browser", "Needs OpenAI's Secure MCP Tunnel. Copies the PowerShell setup (paths only).", "copy");
  extras.querySelector(".hall-choice-options")?.append(
    button("Copy setup for ChatGPT web", "tunnel", () => void copy("tunnel")),
    button("Copy prompt", "prompt", () => void copy("prompt")),
  );
  wrap.append(head, connect, extras);
  for (const el of [wrap, ...wrap.querySelectorAll("*")]) for (const a of scope) el.setAttribute(a, "");
  return wrap;
}

const STATUS_TEXT: Record<ReturnType<typeof targetStatus>, string> = {
  connected: "connected", installed: "not connected", not_installed: "not installed", unknown: "…",
};

/** After a connect: what to do next, from the fresh state. */
function afterConnect(target: AiConnectTarget, s: AiConnectState): { text: string; tone: "ok" | "warn" } {
  const st = targetStatus(s, target);
  if (st === "connected") return { text: `${NAMES[target]} connected. Restart ${target === "claude" ? "Claude" : "the ChatGPT app"}, then ask: "${s.ask}".`, tone: "ok" };
  if (st === "not_installed") {
    return target === "claude"
      ? { text: "Claude isn't installed. Get Claude Desktop from claude.ai/download, open it once, then connect again.", tone: "warn" }
      : { text: "ChatGPT's desktop app (or Codex) isn't set up on this PC. In the browser? Use the tunnel setup below.", tone: "warn" };
  }
  return { text: `${NAMES[target]} couldn't be connected. Coach's log has the details.`, tone: "warn" };
}

function render(): void {
  if (!block?.isConnected) return;
  for (const b of block.querySelectorAll<HTMLButtonElement>("button[data-vc-ai]")) {
    const target = b.dataset.vcAi;
    if (target === "claude" || target === "chatgpt") {
      const on = targetStatus(state, target) === "connected";
      b.classList.toggle("is-active", on);
      b.setAttribute("aria-pressed", String(on));
      b.disabled = pending !== null;
      b.textContent = pending === target ? `Connecting ${NAMES[target]}…` : on ? `${NAMES[target]} ✓` : `Connect ${NAMES[target]}`;
    } else if (target === "tunnel") b.disabled = !!state && !state.command;
  }
  const status = block.querySelector<HTMLElement>(".vc-ai-status");
  if (status) {
    status.textContent = note?.text ?? (state ? `Claude: ${STATUS_TEXT[targetStatus(state, "claude")]} · ChatGPT: ${STATUS_TEXT[targetStatus(state, "chatgpt")]}` : "");
    status.dataset.tone = note?.tone ?? "";
  }
}

/** Puts the block at the end of Settings › General while that tab is shown. True when it is there. */
export function ensureSection(): boolean {
  if (!handlers || inRound()) return false;
  const anchor = document.querySelector(ANCHOR);
  const list = anchor?.parentElement;
  if (!anchor || !list) return false;
  const here = list.querySelector<HTMLElement>(`:scope > .${BLOCK}`);
  if (here) {
    if (here !== list.lastElementChild) list.append(here); // the game or an add-on appended after us
    block = here;
    return true;
  }
  ensureStyle();
  if (!pending) note = null; // a new Settings screen starts without the last connect's message
  const scope = [...anchor.attributes].filter((a) => a.name.startsWith("data-v-")).map((a) => a.name);
  block = build(scope);
  list.append(block);
  render();
  safe(() => handlers?.shown()); // freshly shown: ask Coach for the current state
  return true;
}

/** Coach's answer to settingsOpened, and the fresh state after a connect. */
export function setConnectState(next: AiConnectState): void {
  const done = pending;
  state = next;
  pending = null;
  pendingId = null;
  // Still waiting: an older Coach that sends no connectResult; say what to do from the fresh state instead.
  note = done ? afterConnect(done, next) : note?.kept ? note : null;
  render();
}

/** Coach's answer to one connectAi: its message is shown exactly as Coach wrote it. Stale answers are ignored. */
export function setConnectResult(requestId: string, result: AiConnectResult): void {
  if (!pending || requestId !== pendingId || result.target !== pending) return;
  pending = null;
  pendingId = null;
  note = { text: result.message, tone: result.ok ? "ok" : "warn", kept: true };
  render();
}

export function mountSettingsSection(next: SettingsHandlers): () => void {
  handlers = next;
  if (isStudioPage()) return () => { handlers = null; };
  ensureSection();
  if (!watching) {
    watching = true;
    let queued = false;
    // Cheap: one querySelector per animation frame with mutations, and the shared watcher sleeps while locked.
    watchPage(() => {
      if (queued) return;
      queued = true;
      requestAnimationFrame(() => { queued = false; safe(() => void ensureSection()); });
    }, { childList: true, subtree: true });
  }
  return () => {
    handlers = null;
    block?.remove();
    block = null;
  };
}

/** Tests: forget module state. */
export function resetSettingsSection(): void {
  handlers = null; state = null; pending = null; pendingId = null; note = null; block = null;
}

export const settingsSection: Hook = {
  feature: "settingsSection",
  probe: () => guard(() => {
    if (typeof document === "undefined") return fail("no document");
    if (isStudioPage()) return fail("Creator page: no settings");
    if (!document.querySelector(HOME)) return fail(`openVaim's home (${HOME}) not on this page`);
    if (document.querySelector(`.${BLOCK}`)) return ok("AI coach block in Settings › General");
    return ok(document.querySelector(ANCHOR) ? "Settings › General shown (AI coach block mounts with it)" : "Settings not open (AI coach block mounts in General)");
  }),
};
