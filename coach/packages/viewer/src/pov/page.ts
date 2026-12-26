/**
 * 3D match player page: openVaim's map and models (served by Coach from the user's install), the whole match from
 * the own eyes, the worst moments marked. Nothing is recorded or saved.
 * J/K previous/next mistake, Space play, 1-3 speed, ←/→ 1 s (Shift: 5 s), Esc closes.
 * Review modes ("mistakes", "fatal"): one mistake at a time, stopped at its end with "Play it better" (Enter),
 * "Watch again" (R) and "Next mistake" (K, →).
 */
import { z } from "@vaim-coach/contracts";
import { TOKENS_CSS } from "@vaim-coach/ui-theme";
import { ensureFonts } from "@vaim-coach/ui-theme/fonts";
import { keyAction } from "../keys.js";
import { Hud } from "./hud.js";
import { Motion } from "./motion.js";
import { advance, causeTags, debuffTitle, firstMark, markCovering, MODE_TITLE, reviewMarks, reviewSpeed, stepMark } from "./review.js";
import { PovMatch, PovSetup, type PovMark } from "./scene.js";
import { Stage } from "./stage.js";

/** The picture stops this long at first sight of a marked enemy. */
const FREEZE_MS = 1500;

/**
 * VALORANT client look: deep navy plates, coral primary, off-white text, thin gold accents. Bahnschrift (Windows DIN)
 * in spaced capitals, chamfered corners by clip-path, hairline frames with corner brackets and ticks.
 * Motion: one intro when the page is ready and a short re-entry of the mistake card. transform/opacity only, nothing
 * runs during playback, all off with prefers-reduced-motion.
 */
const CSS = `
:root{--vc-red2:#ff6b77;--vc-plate:rgba(15,25,35,.9)}
html,body{margin:0;height:100%;background:var(--vc-navy);color:var(--vc-paper);font:500 15px/1.2 var(--vc-font);overflow:hidden;-webkit-font-smoothing:antialiased}
#stage{position:fixed;inset:0}
#stage canvas{position:absolute;display:block}
.caps{font-family:var(--vc-font-cond);font-weight:600;letter-spacing:.2em;text-transform:uppercase}
#msg{position:fixed;inset:0;display:flex;align-items:center;justify-content:center;gap:14px;font-size:15px;color:var(--vc-paper);pointer-events:none}
#msg::before,.mark{content:"";display:inline-block;width:9px;height:9px;background:var(--vc-coral);transform:rotate(45deg)}
#top{position:fixed;top:20px;left:24px;display:flex;align-items:center;gap:10px;font-size:11px;color:var(--vc-paper);pointer-events:none}
#top .mark{width:7px;height:7px;margin-right:2px}
#top b{color:var(--vc-coral);font-weight:700}
#top i{width:1px;height:12px;background:var(--vc-gold);opacity:.8}
#top span{opacity:.75}
#ui{position:fixed;left:0;right:0;bottom:0;box-sizing:border-box;padding:84px 24px 18px;background:linear-gradient(rgba(15,25,35,0),rgba(15,25,35,.78) 42%,rgba(15,25,35,.96));display:flex;flex-direction:column;gap:10px}
#ui:not(.ready),#top:not(.ready){visibility:hidden}

#card{position:relative;max-width:min(760px,90vw);box-sizing:border-box;margin-bottom:6px;padding:12px 34px 15px 24px;
background:linear-gradient(-45deg,transparent 0 9.4px,var(--vc-line-2) 9.4px 10.4px,transparent 10.4px),linear-gradient(90deg,rgba(15,25,35,.95),rgba(15,25,35,.86));
box-shadow:inset 0 0 0 1px var(--vc-line);clip-path:polygon(0 0,100% 0,100% calc(100% - 14px),calc(100% - 14px) 100%,0 100%);transition:opacity .15s}
#card::before{content:"";position:absolute;left:0;top:0;bottom:0;width:4px;background:var(--vc-coral)}
#card::after{content:"";position:absolute;top:6px;right:6px;width:9px;height:9px;border-top:1px solid var(--vc-gold);border-right:1px solid var(--vc-gold)}
#card small{display:flex;align-items:center;gap:10px;font-size:12px;font-variant-numeric:tabular-nums}
#card small span{color:var(--vc-coral);font-weight:700}
#card small i{width:1px;height:11px;background:var(--vc-gold)}
#card small em{font-style:normal;color:var(--vc-gold)}
#card b{display:block;margin-top:5px;font:900 40px/1 var(--vc-display);letter-spacing:.01em;text-transform:uppercase}
#tags{display:flex;flex-wrap:wrap;gap:6px;margin-top:9px}
#tags:empty{display:none}
#tags i{padding:3px 9px 2px;font:600 11px/1.3 var(--vc-font-cond);font-style:normal;letter-spacing:.16em;text-transform:uppercase;color:var(--vc-gold);box-shadow:inset 0 0 0 1px var(--vc-line-2)}
#tags i.unseen{color:var(--vc-paper)}
#tags i.died{color:var(--vc-coral)}
#after{margin-top:14px;padding-top:12px;border-top:1px solid var(--vc-line)}
#after[hidden]{display:none}

.row{display:flex;gap:8px;align-items:center}
.row.side{flex:1 1 0;min-width:max-content}
.row.end{justify-content:flex-end}
.bar{padding-top:12px;border-top:1px solid var(--vc-line);position:relative}
.bar::before,.bar::after{content:"";position:absolute;top:-1px;width:28px;height:1px;background:var(--vc-gold)}
.bar::before{left:0}.bar::after{right:0}
button{font:inherit;color:inherit;cursor:pointer;border:0}
.row button{position:relative;flex:none;height:38px;padding:0 18px;overflow:hidden;color:var(--vc-paper);font-family:var(--vc-font-cond);font-size:14px;font-weight:600;letter-spacing:.12em;text-transform:uppercase;white-space:nowrap;
background:linear-gradient(-45deg,transparent 0 5.9px,var(--vc-line-2) 5.9px 6.9px,transparent 6.9px),rgba(15,25,35,.7);box-shadow:inset 0 0 0 1px var(--vc-line-2);
clip-path:polygon(0 0,100% 0,100% calc(100% - 9px),calc(100% - 9px) 100%,0 100%)}
.row button::before{content:"";position:absolute;inset:0;background:rgba(236,232,225,.13);transform:scaleX(0);transform-origin:0 50%;transition:transform .22s var(--vc-ease)}
.row button:hover:not(:disabled)::before{transform:scaleX(1)}
.row button>span{position:relative}
.row button:focus-visible{outline:0;box-shadow:inset 0 0 0 2px var(--vc-paper)}
.row button.main{background:var(--vc-coral);box-shadow:none;color:#fff;font-weight:700}
.row button.main::before{background:rgba(255,255,255,.16)}
.row button.main:focus-visible{box-shadow:inset 0 0 0 2px #fff}
.row button[aria-pressed=true]{background:var(--vc-paper);color:var(--vc-navy);box-shadow:none;font-weight:700}
.row button:disabled{opacity:.42;cursor:default}
.ai span::before{content:"";display:inline-block;width:11px;height:11px;margin:0 9px 0 -2px;vertical-align:-1px;background:var(--vc-coral);clip-path:polygon(50% 0,61% 39%,100% 50%,61% 61%,50% 100%,39% 61%,0 50%,39% 39%)}
#play{min-width:112px}
#speeds{display:flex;gap:1px;margin-left:6px}
#speeds button{padding:0 13px;font-variant-numeric:tabular-nums;letter-spacing:.06em;clip-path:none;background:rgba(15,25,35,.7)}
#speeds button:last-child{clip-path:polygon(0 0,100% 0,100% calc(100% - 9px),calc(100% - 9px) 100%,0 100%)}
#speeds button[aria-pressed=true]{background:var(--vc-paper)}
#where{display:flex;align-items:baseline;gap:12px;white-space:nowrap;font-variant-numeric:tabular-nums}
#where span{font-size:12px;color:var(--vc-paper-dim)}
#where b{font:700 32px/1 var(--vc-display);letter-spacing:.03em;min-width:56px}
.head{display:flex;align-items:flex-end;justify-content:space-between;gap:24px}
#note{position:relative;max-width:440px;margin-bottom:6px;padding:10px 16px 10px 18px;font-size:14px;letter-spacing:.03em;line-height:1.3;background:rgba(15,25,35,.92);box-shadow:inset 0 0 0 1px var(--vc-line);clip-path:polygon(10px 0,100% 0,100% 100%,0 100%,0 10px)}
#note::before{content:"";position:absolute;left:0;top:10px;bottom:0;width:3px;background:var(--vc-gold)}
#note:empty{visibility:hidden}
#keys{display:flex;align-items:center;gap:6px;margin-left:10px;font-size:11px;color:var(--vc-paper-dim);white-space:nowrap}
#keys kbd{min-width:10px;padding:2px 5px;font:600 11px/1 var(--vc-font);text-align:center;color:var(--vc-paper);border:1px solid var(--vc-line-2)}
#keys kbd+i{margin-right:8px;font-style:normal}
.row.side.end{flex:1 0 auto}
@media(max-width:1880px){#keys{display:none}}
@media(max-width:1500px){.row button{padding:0 11px;letter-spacing:.06em}#speeds button{padding:0 9px}#where{gap:8px}#where b{font-size:22px;min-width:48px}.bar{gap:6px}}

#line{position:relative;height:46px;cursor:pointer;touch-action:none;
background:repeating-linear-gradient(90deg,var(--vc-line) 0 1px,transparent 1px 2%) 0 39px/100% 4px no-repeat}
#line::before,#line::after{content:"";position:absolute;top:17px;width:5px;height:18px;border:1px solid var(--vc-gold);pointer-events:none}
#line::before{left:-10px;border-right:0}#line::after{right:-10px;border-left:0}
#line .r{position:absolute;top:22px;height:8px;box-sizing:border-box;border-right:3px solid transparent;background:rgba(236,232,225,.15) padding-box;transform-origin:0 50%}
#line .r:hover{background-color:rgba(236,232,225,.26)}
#line .r.now{background-color:rgba(236,232,225,.34)}
#line .n{position:absolute;top:2px;font-family:var(--vc-font-cond);font-size:11px;font-weight:600;letter-spacing:.12em;color:var(--vc-paper-dim);transform:translateX(-50%);white-space:nowrap;pointer-events:none}
#line .n.now{color:var(--vc-paper)}
#line .fight{position:absolute;top:24px;height:4px;background:rgba(236,232,225,.55);min-width:3px;pointer-events:none}
#line .bad{position:absolute;top:13px;width:14px;height:22px;margin-left:-7px;padding:0;background:var(--vc-coral);z-index:1;clip-path:polygon(0 0,100% 0,100% 58%,50% 100%,0 58%);transition:transform .15s var(--vc-ease)}
#line .bad:hover{background:var(--vc-red2);transform:translateY(-3px)}
#line .bad:focus-visible{outline:0;background:#fff}
#line .bad.done{background:var(--vc-teal)}
#line .bad.died::after{content:"";position:absolute;left:3px;right:3px;top:3px;height:2px;background:var(--vc-paper)}
#line .dbf{position:absolute;top:33px;height:3px;min-width:3px;background:rgba(236,232,225,.85)}
#line .dbf.concuss{background:var(--vc-violet)}
#line u{position:absolute;top:14px;height:26px;width:2px;margin-left:-1px;background:var(--vc-paper);box-shadow:0 0 0 1px rgba(15,25,35,.85);z-index:2;pointer-events:none}
#line u::before{content:"";position:absolute;top:-5px;left:-3px;width:6px;height:6px;background:var(--vc-paper);transform:rotate(45deg)}

@keyframes up{from{opacity:0;transform:translateY(26px)}}
@keyframes fade{from{opacity:0}}
@keyframes draw{from{opacity:0;transform:scaleX(0)}}
@keyframes drop{from{opacity:0;transform:translateY(-12px)}}
@keyframes left{from{opacity:0;transform:translateX(-48px)}}
.intro#ui,.intro#top{animation:up .42s var(--vc-ease) both}
.intro#top{animation-name:fade}
.intro #line::before,.intro #line::after,.intro .bar::before,.intro .bar::after{animation:fade .3s .1s both}
.intro #line .r{animation:draw .34s var(--vc-ease) both;animation-delay:calc(110ms + var(--d))}
.intro #line .n{animation:fade .3s both;animation-delay:calc(160ms + var(--d))}
.intro #line .fight,.intro #line .dbf,.intro #line u{animation:fade .25s .5s both}
.intro #line .bad{animation:drop .26s var(--vc-ease) both;animation-delay:calc(540ms + var(--d) / 4)}
.intro #card{animation:left .38s var(--vc-ease) .26s both}
.intro #note{animation:fade .3s .5s both}
.intro .bar>*{animation:up .32s var(--vc-ease) both;animation-delay:.36s}
.intro .bar>:nth-child(2){animation-delay:.42s}
.intro .bar>:nth-child(3){animation-delay:.48s}
@media(prefers-reduced-motion:reduce){.intro,.intro *,.intro ::before,.intro ::after{animation:none!important}.row button::before,#line .bad{transition:none}}
`;

const get = async (name: string) => {
  const r = await fetch(name);
  if (!r.ok) throw new Error(`${name}: HTTP ${r.status}`);
  return r.arrayBuffer();
};
const json = async (name: string): Promise<unknown> => JSON.parse(new TextDecoder().decode(await get(name)));
const post = async (path: string, body = "") => {
  const r = await fetch(path, { method: "POST", body });
  if (!r.ok) throw new Error(`HTTP ${r.status}`);
};
/** Coach's answer to the "Claude" button. */
const ClaudeReply = z.object({ ok: z.boolean(), message: z.string().min(1).max(500) });
const CLAUDE_FAILED = "Could not connect Claude. Try it in Settings, General.";
const connectClaude = async (): Promise<string> => {
  const r = await fetch("claude", { method: "POST", body: "" });
  if (r.status !== 200) throw new Error(`HTTP ${r.status}`);
  return ClaudeReply.parse(await r.json()).message;
};
const still = () => globalThis.matchMedia?.("(prefers-reduced-motion: reduce)").matches ?? false;

function el<K extends keyof HTMLElementTagNameMap>(tag: K, props: Partial<HTMLElementTagNameMap[K]> = {}, ...kids: Node[]): HTMLElementTagNameMap[K] {
  const e = Object.assign(document.createElement(tag), props);
  e.append(...kids);
  return e;
}
const clock = (ms: number) => `${Math.floor(ms / 60_000)}:${String(Math.floor(ms / 1000) % 60).padStart(2, "0")}`;

async function run(): Promise<void> {
  const area = el("div", { id: "stage" });
  const msg = el("div", { id: "msg", className: "caps", textContent: "Loading match" });
  const ui = el("div", { id: "ui" });
  const topMode = el("span", { textContent: MODE_TITLE.video });
  const top = el("div", { id: "top", className: "caps" }, el("i", { className: "mark" }), el("b", { textContent: "Coach" }), el("i"), topMode);
  ensureFonts();
  document.head.append(el("style", { textContent: TOKENS_CSS + CSS }));
  document.body.append(area, msg, top, ui);
  const warn = (m: string) => void post("log", m).catch(() => {});

  const setup = PovSetup.parse(await json("setup.json"));
  const { view } = setup.look;
  const stage = new Stage(setup, get, warn);
  const overlay = el("canvas");
  const ctx = overlay.getContext("2d");
  if (!ctx) throw new Error("no 2D canvas");
  area.append(stage.canvas, overlay);
  const hud = new Hud(ctx, setup.look.crosshair, { perHeight: 1 / view.height, stretch: view.hudStretch });
  let size = { w: 0, h: 0 };
  const fit = () => {
    // A 16:9 screen inside the window, and the picture inside that, as the game would show it.
    const sh = Math.min(area.clientHeight, (area.clientWidth * 9) / 16);
    const w = ((sh * 16) / 9) * view.w;
    const h = sh * view.h;
    const dpr = globalThis.devicePixelRatio || 1;
    size = { w: Math.round(w * dpr), h: Math.round(h * dpr) };
    for (const c of [stage.canvas, overlay]) {
      Object.assign(c.style, { width: `${w}px`, height: `${h}px`, left: `${(area.clientWidth - w) / 2}px`, top: `${(area.clientHeight - h) / 2}px` });
    }
    stage.resize(size.w, size.h);
    overlay.width = size.w;
    overlay.height = size.h;
  };
  addEventListener("resize", fit);
  fit();

  const map = stage.loadMap();
  map.catch(() => {}); // awaited below
  const data = PovMatch.parse(await json("match.json"));
  const motion = new Motion(new Float32Array(await get("motion.bin")), data.motion);
  /** One mistake at a time, each stopping at its end. */
  const review = data.mode !== "video";
  topMode.textContent = MODE_TITLE[data.mode];
  const tops = reviewMarks(data.marks);
  const first = review ? firstMark(tops, data.startId) : data.marks.find((m) => m.id === data.startId);
  const start = data.rounds[0]?.start ?? 0;
  const end = data.rounds.at(-1)?.end ?? 0;

  let t = first?.from ?? start;
  let playing = true;
  let speed = review ? reviewSpeed(setup.speeds) : Math.max(...setup.speeds);
  /** Review: the mistake being played (null after scrubbing away from all of them), and whether it stopped at its end. */
  let cur: PovMark | null = review ? (first ?? null) : null;
  let ended = false;
  /** Milliseconds left of the stop at first sight, and the mark it belongs to. */
  let stop = 0;
  let stopped: PovMark | null = null;
  const markAt = (): PovMark | null => cur ?? data.marks.find((m) => m.top && t >= m.from && t <= m.to + 1000) ?? null;
  /** What "Train this" drills: the marked mistake, else the fight closest to now in this round. */
  const fightAt = (): PovMark | null => {
    const r = data.rounds.find((x) => t >= x.start && t < x.end);
    const gap = (m: PovMark) => Math.max(m.from - t, t - m.to, 0);
    return markAt() ?? data.marks.filter((m) => r && m.sight >= r.start && m.sight < r.end).sort((a, b) => gap(a) - gap(b))[0] ?? null;
  };

  const seek = (to: number, play = playing) => {
    t = Math.min(end - 1, Math.max(start, to));
    stop = 0;
    stopped = null;
    playing = play;
    ended = false;
    if (review) cur = markCovering(tops, t, end);
    sync();
  };
  /** Review: play this mistake from its start. */
  const go = (m: PovMark) => {
    seek(m.from, true);
    cur = m;
    sync();
  };
  const jump = (dir: 1 | -1) => {
    if (review) {
      const m = stepMark(tops, cur, t, dir);
      if (m) go(m);
      else if (dir > 0 && ended) window.close(); // "Done" on the last one
      return;
    }
    const m = dir > 0 ? tops.find((x) => x.from > t + 1) : tops.findLast((x) => x.from < t - 1500);
    if (m) seek(m.from, true);
  };
  const button = (text: string, title: string, on: () => void) => {
    const b = el("button", { title, type: "button" }, el("span", { textContent: text }));
    b.onclick = () => {
      on();
      b.blur(); // so Space keeps meaning play / pause
    };
    return b;
  };
  const label = (b: HTMLButtonElement, text: string) => {
    if (b.textContent !== text) b.replaceChildren(el("span", { textContent: text }));
  };
  const toggle = () => {
    if (ended && cur) return go(cur); // stopped at the end: play is "again"
    playing = !playing;
    sync();
  };
  const setSpeed = (n: number) => {
    speed = setup.speeds[n] ?? speed;
    sync();
  };
  const bPlay = button("Pause", "Play / pause (Space)", toggle);
  const bSpeed = setup.speeds.map((s, n) => button(`${s}×`, `Speed (${n + 1})`, () => setSpeed(n)));
  const bDone = button("Got it", "Mark this moment as watched", () => {
    const m = markAt();
    if (!m?.clip) return;
    post(`reviewed/${encodeURIComponent(m.id)}`).then(
      () => {
        m.reviewed = true;
        sync();
      },
      (e: unknown) => warn(`not saved: ${String(e)}`),
    );
  });
  const whereRound = el("span", { className: "caps" });
  const whereClock = el("b");
  const where = el("span", { id: "where" }, whereRound, whereClock);
  const note = el("span", { id: "note" });
  note.setAttribute("role", "status");
  const whenN = el("span");
  const whenAt = el("em");
  const when = el("small", { className: "caps" }, whenN, el("i"), whenAt);
  const what = el("b");
  const tags = el("div", { id: "tags" });
  const after = el("div", { id: "after", className: "row", hidden: true });
  const card = el("div", { id: "card" }, when, what, tags, after);
  const train = (what: string) => {
    playing = false;
    bTrain.disabled = bDeaths.disabled = bBetter.disabled = true;
    note.textContent = "Building your drill…";
    post(what).then(
      () => (note.textContent = "Drill started in openVaim"),
      (e: unknown) => {
        bTrain.disabled = bDeaths.disabled = bBetter.disabled = false;
        note.textContent = "Could not start the drill. Is openVaim open?";
        warn(`train: ${String(e)}`);
      },
    );
  };
  const better = () => {
    const m = fightAt();
    if (m && !bTrain.disabled) train(`train/${encodeURIComponent(m.id)}`);
  };
  const bTrain = button(review ? "Play it better" : "Train this", "Play this exact fight as a drill in openVaim", better);
  const bDeaths = review
    ? button(`Play all ${tops.length}`, "Replay every one of these as a drill, one after the other", () => train("set"))
    : button("All my deaths", "Replay every death of this match, one after the other", () => train("deaths"));
  if (review && !tops.length) bDeaths.style.display = "none";
  // Review: what stands on the card when a mistake has stopped at its end.
  const bBetter = button("Play it better", "Play this exact fight as a drill in openVaim (Enter)", better);
  const bAgain = button("Watch again", "Watch this mistake again (R)", () => cur && go(cur));
  const bNext = button("Next mistake", "Next mistake (K)", () => jump(1));
  bBetter.classList.add("main");
  after.append(bBetter, bAgain, bNext);
  const bClaude = button("Claude", "Connect Claude to your Coach data", () => {
    bClaude.disabled = true;
    note.textContent = "Connecting Claude…";
    connectClaude().then(
      (m) => (note.textContent = m),
      (e: unknown) => {
        note.textContent = CLAUDE_FAILED;
        warn(`claude: ${String(e)}`);
      },
    ).finally(() => (bClaude.disabled = false));
  });
  const line = el("div", { id: "line" });
  const head = el("u");
  bPlay.id = "play";
  bClaude.id = "claude";
  bClaude.classList.add("ai");
  bTrain.classList.add("main");
  const keys = el("span", { id: "keys" });
  const hints: [string[], string][] = review
    ? [[["J", "K"], "Mistakes"], [["Enter"], "Play it better"], [["R"], "Again"], [["Space"], "Play"]]
    : [[["J", "K"], "Mistakes"], [["Space"], "Play"], [["←", "→"], "Skip"]];
  for (const [k, what] of hints) {
    keys.append(...k.map((x) => el("kbd", { textContent: x })), el("i", { textContent: what }));
  }
  keys.setAttribute("aria-hidden", "true");
  ui.append(
    el("div", { className: "head" }, card, note),
    line,
    el("div", { className: "row bar" },
      el("div", { className: "row side" }, where, keys),
      el("div", { className: "row" }, button("◀ Mistake", "Previous mistake (J)", () => jump(-1)), bPlay, button("Mistake ▶", "Next mistake (K)", () => jump(1)), el("div", { id: "speeds" }, ...bSpeed)),
      el("div", { className: "row side end" }, bDone, bDeaths, bClaude, bTrain, button("Close", "Close (Esc)", () => window.close()))),
  );

  let shown: PovMatch["rounds"][number] | null = null;
  const round = () => stage.round(t);
  // The whole match at true length: one block per round, a red pin per mistake, a thin bar per other fight.
  const pct = (x: number) => `${((Math.min(end, Math.max(start, x)) - start) / Math.max(1, end - start)) * 100}%`;
  const at = <T extends HTMLElement>(e: T, left: number, right?: number): T => {
    e.style.left = pct(left);
    if (right !== undefined) e.style.width = `${((right - left) / Math.max(1, end - start)) * 100}%`;
    return e;
  };
  // Intro: the track draws in left to right, one round after the other, in about 300 ms whatever the match length.
  const delay = (e: HTMLElement, x: number) => {
    e.style.setProperty("--d", `${Math.round(((x - start) / Math.max(1, end - start)) * 300)}ms`);
    return e;
  };
  const blocks = data.rounds.map((r) => ({
    r,
    parts: [
      delay(at(el("div", { className: "r", title: `Round ${r.round + 1}, ${clock(r.end - r.start)} long` }), r.start, r.end), r.start),
      delay(at(el("span", { className: "n", textContent: `R${r.round + 1}` }), (r.start + r.end) / 2), r.start),
    ],
  }));
  const pins = tops.map((m) => {
    const b = delay(at(button("", m.line, () => (review ? go(m) : seek(m.from, true))), m.sight), m.sight);
    b.className = m.died ? "bad died" : "bad";
    b.setAttribute("aria-label", m.line);
    b.addEventListener("pointerdown", (e) => e.stopPropagation());
    return { m, b };
  });
  line.append(...blocks.flatMap((b) => b.parts), ...data.marks.filter((m) => !m.top).map((m) => at(el("i", { className: "fight", title: m.line }), m.sight, m.to)), ...data.debuffs.map((d) => at(el("i", { className: `dbf ${d.kind}`, title: debuffTitle(d) }), d.from, d.to)), ...pins.map((p) => p.b), head);
  let carded: PovMark | null = null;
  /** No card re-entry while the intro runs. */
  let introUntil = Infinity;
  const sync = () => {
    const r = round();
    if (r !== shown) {
      shown = r;
      for (const b of blocks) for (const p of b.parts) p.classList.toggle("now", b.r === r);
    }
    label(bPlay, playing ? "Pause" : "Play");
    bSpeed.forEach((b, n) => b.setAttribute("aria-pressed", String(setup.speeds[n] === speed)));
    const m = markAt();
    bDone.style.visibility = m?.clip ? "visible" : "hidden";
    // Stopped at the end, the card carries the main button.
    bTrain.style.visibility = fightAt() && !ended ? "visible" : "hidden";
    if (after.hidden === ended) {
      after.hidden = !ended;
      if (ended && !still()) after.animate([{ opacity: 0, transform: "translateY(8px)" }, { opacity: 1, transform: "none" }], { duration: 240, easing: "cubic-bezier(.2,.75,.15,1)" });
    }
    if (ended) label(bNext, cur && stepMark(tops, cur, t, 1) ? "Next mistake" : "Done");
    for (const p of pins) p.b.classList.toggle("done", p.m.reviewed);
    bDone.disabled = !!m?.reviewed;
    label(bDone, m?.reviewed ? "✓ Got it" : "Got it");
    card.style.opacity = m ? "1" : "0";
    if (m && m !== carded) {
      carded = m;
      // "R8 0:47 · what happened · lost"
      const [at0 = "", ...rest] = m.line.split(" · ");
      whenN.textContent = `Mistake ${tops.indexOf(m) + 1} of ${tops.length}`;
      whenAt.textContent = at0;
      what.textContent = rest.join(" · ");
      tags.replaceChildren(...causeTags(m).map((x) => el("i", { className: x.kind, textContent: x.text })));
      if (performance.now() > introUntil && !still()) {
        card.animate([{ opacity: 0, transform: "translateX(-28px)" }, { opacity: 1, transform: "none" }], { duration: 260, easing: "cubic-bezier(.2,.75,.15,1)" });
      }
    }
  };
  const scrub = (e: PointerEvent) => {
    const b = line.getBoundingClientRect();
    seek(start + Math.min(1, Math.max(0, (e.clientX - b.left) / b.width)) * (end - start));
  };
  line.addEventListener("pointerdown", (e) => {
    line.setPointerCapture(e.pointerId);
    scrub(e);
  });
  line.addEventListener("pointermove", (e) => {
    if (line.hasPointerCapture(e.pointerId)) scrub(e);
  });
  addEventListener("keydown", (e) => {
    const a = keyAction(e.key);
    if (e.key === "Escape") window.close();
    if (review && !e.repeat && !(e.target instanceof HTMLButtonElement)) {
      const own = e.key === "Enter" ? better : e.key === "r" || e.key === "R" ? () => cur && go(cur) : e.key === "ArrowRight" && ended ? () => jump(1) : null;
      if (own) {
        e.preventDefault();
        own();
        return;
      }
    }
    if (!a) return;
    e.preventDefault();
    if (a.kind === "prev") jump(-1);
    else if (a.kind === "next") jump(1);
    else if (a.kind === "toggle") toggle();
    else if (a.kind === "speed") setSpeed(a.index);
    else if (a.kind === "seek") seek(t + a.deltaMs * (e.shiftKey ? 5 : 1));
  });

  await Promise.all([map, stage.loadMatch(data, motion, t)]);
  msg.remove();
  await post("ready", String(Math.round(performance.now())));
  sync();
  // One choreographed entry (CSS, transform/opacity only), then the classes go so nothing is left animating.
  for (const e of [ui, top]) e.classList.add("ready", "intro");
  introUntil = performance.now() + 1000;
  setTimeout(() => {
    for (const e of [ui, top]) e.classList.remove("intro");
  }, 1000);

  let last = performance.now();
  let failed = false;
  let shownRound = "";
  let shownClock = "";
  const frame = (now: number) => {
    const dt = Math.min(100, now - last);
    last = now;
    if (playing && stop > 0) stop -= dt;
    else if (playing) {
      // Review: inside the mistake only, and no further than its end.
      const step = review ? advance(tops, cur, t, t + dt * speed, end) : null;
      if (step) cur = step.cur;
      const next = step ? step.t : Math.min(end - 1, t + dt * speed);
      // Nothing to stop at when the enemy was never in sight.
      const m = tops.find((x) => x !== stopped && !x.unseen && (!review || x === cur) && x.sight > t - 1 && x.sight <= next);
      if (m) stop = FREEZE_MS;
      if (m) stopped = m;
      t = m ? m.sight : next;
      if (step?.ended && !m) ended = true;
      if (t >= end - 1 || ended) playing = false;
    }
    const r = round();
    head.style.left = pct(t);
    const wr = `Round ${r.round + 1} / ${data.rounds.length}`;
    const wc = clock(t - r.start);
    if (wr !== shownRound) whereRound.textContent = shownRound = wr;
    if (wc !== shownClock) whereClock.textContent = shownClock = wc;
    sync();
    try {
      // Also shown while paused right on the moment.
      const frozen = !!stopped && t === stopped.sight;
      const s = stage.draw(t, frozen ? stopped : markAt(), frozen, size.w, size.h);
      if (s) hud.draw(s, size.w, size.h);
    } catch (e) {
      if (!failed) warn(`draw: ${String(e)}`);
      failed = true;
    }
    requestAnimationFrame(frame);
  };
  requestAnimationFrame(frame);
}

run().catch((e: unknown) => post("error", e instanceof Error ? `${e.message}\n${e.stack ?? ""}` : String(e)));
