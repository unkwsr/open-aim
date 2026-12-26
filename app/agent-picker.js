// In-game agent picker (10 Nov 2026): press N in a round (or on the pause screen) to choose Jett,
// Neon or Chamber (added 13 Nov). The choice is saved like the old lobby button did (localStorage "aim-agent", read by the game
// when a round is set up; see site/local/neon-kit.mjs), sent to the threaded game worker, and the round
// restarts so the new agent's abilities apply right away. Keys while open: 1 / 2 pick, arrows + Enter,
// N or Esc close. Styled with the esports theme variables (theme-esports.css).
(() => {
  if (window.__aimAgentPicker) return;
  window.__aimAgentPicker = true;

  const AGENTS = [
    { id: "jett", name: "Jett", role: "Duelist", face: "/local/loading/faces/jett.png",
      kit: [["tailwind", "Tailwind"], ["updraft", "Updraft"], ["cloudburst", "Cloudburst"], ["bladestorm", "Blade Storm"]] },
    { id: "neon", name: "Neon", role: "Duelist", face: "/local/loading/faces/neon.png",
      kit: [["highGear", "High Gear"], ["Right-click", "Slide while sprinting"]] },
    // Chamber (13 Nov 2026): abilities on top of your gun, see site/local/chamber-kit.mjs.
    { id: "chamber", name: "Chamber", role: "Sentinel", face: "/local/loading/faces/chamber.png",
      kit: [["headhunter", "Headhunter"], ["tourdeforce", "Tour de Force"]] },
    // Reyna (26 Nov 2026): Devour / Dismiss on soul orbs from kills (Empress removed); site/local/reyna-kit.mjs.
    // Own Controls tab since 30 Nov 2026 (agent-keybinds-v2); before, she used Jett's Q / E.
    { id: "reyna", name: "Reyna", role: "Duelist", face: "/local/loading/faces/reyna.png",
      kit: [["reynaDevour", "Devour"], ["reynaDismiss", "Dismiss"]] },
    // Iso (28 Nov 2026): Double Tap only, own key since 30 Nov (isoDoubleTap); site/local/iso-kit.mjs.
    { id: "iso", name: "Iso", role: "Duelist", face: "/local/loading/faces/iso.png",
      kit: [["isoDoubleTap", "Double Tap"]] },
    // Raze (29 Nov 2026): Blast Pack (Q) and Showstopper (X), own keys since 30 Nov; site/local/raze-kit.mjs.
    { id: "raze", name: "Raze", role: "Duelist", face: "/local/loading/faces/raze.png",
      kit: [["razeBlastPack", "Blast Pack"], ["razeShowstopper", "Showstopper"]] },
    // Cypher: own Controls tab since 18 Dec 2026 (cypher-keybinds-v1); before, he used Jett's C / Q / E.
    { id: "cypher", name: "Cypher", role: "Sentinel", face: "/local/loading/faces/cypher.png",
      kit: [["cypherTrapwire", "Trapwire"], ["cypherCage", "Cyber Cage"], ["cypherSpycam", "Spycam"]] },
  ];
  // local-agents-v1: extracted from the player's own VALORANT files (main.js fills the list).
  // Hush (hush-kit-v1, 22 Dec 2026): all four abilities on the Jett keys, so no Controls tab of her own yet.
  const LOCAL_KITS = { hush: ["Duelist", [["cloudburst", "Flow"], ["updraft", "Flashbulb"], ["tailwind", "Displacement"], ["bladestorm", "Suspension"]]] };
  for (const a of window.__aimLocalAgents || []) if (a.arms) {
    const [role, kit] = LOCAL_KITS[a.id] || ["No abilities yet", []];
    AGENTS.push({ id: a.id, name: a.name, role, face: "/local/loading/faces/" + a.id + ".png", kb: false, kit });
  }
  const nativeAgents = [...AGENTS, { id: "smonk", name: "Clove", role: "Controller",
    face: "/local/loading/faces/clove.png", kb: false, kit: [] }];
  const roster = () => {
    try {
      return window.__aimDesktop?.native && localStorage.getItem("aim-3d-engine-v1") === "native" &&
        (!window.__aimDrillPreparation || (window.__aimNativeEngine?.engine === window.__aimDrillPreparation.engine &&
          window.__aimNativeEngine?.state?.() !== "web")) ? nativeAgents : AGENTS;
    } catch { return AGENTS; }
  };
  const read = () => {
    try {
      const agents = roster();
      if (agents === nativeAgents && localStorage.getItem("aim-native-agent") === "smonk") return "smonk";
      const v = localStorage.getItem("aim-agent");
      return AGENTS.some(a => a.id === v) ? v : "jett";
    } catch { return "jett"; }
  };

  // vc-ui: VALORANT agent select on the v2 design system. Big display name + kit on the left,
  // a row of chevron agent-card slots, yours flagged with the hex badge. Opens mid-round: one-shot entry under
  // 250 ms (transform/opacity only), no blur.
  const css = `
  .aim-agent-pick:not(#vc):not(#es) { --es-head: var(--vc-font-cond, "Barlow Semi Condensed", "Bahnschrift", sans-serif); position: fixed; inset: 0; z-index: 2147483000; display: grid; place-items: center;
    background: radial-gradient(60% 70% at 18% 40%, rgba(255,70,85,.12), transparent 70%), linear-gradient(90deg, rgba(10,14,22,.985), rgba(10,14,22,.95) 55%, rgba(10,14,22,.9)); color: var(--vc-paper, #ece8e1); font-family: var(--es-head) !important; overflow: hidden; }
  /* vc-ui: layered static backdrop (grid, agent art, outline name, planes, rulers, circuit) and a header strip */
  .aim-agent-pick:not(#vc):not(#es) .ap-bg { position: absolute; inset: 0; pointer-events: none; }
  .aim-agent-pick:not(#vc):not(#es) .ap-bg > * { position: absolute; }
  .aim-agent-pick:not(#vc):not(#es) .ap-grid { inset: 0; background: url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='64' height='64'%3E%3Cpath d='M64 0H0v64' fill='none' stroke='%23ece8e1' stroke-opacity='.045'/%3E%3Ccircle cx='0' cy='0' r='1.3' fill='%23ece8e1' fill-opacity='.16'/%3E%3C/svg%3E") 0 0/64px 64px;
    -webkit-mask: radial-gradient(80% 80% at 40% 50%, #000 30%, transparent); mask: radial-gradient(80% 80% at 40% 50%, #000 30%, transparent); }
  .aim-agent-pick:not(#vc):not(#es) .ap-ghost { --es-head: var(--vc-display); left: -.03em; bottom: -.18em; font: 900 360px/1 var(--vc-display) !important; letter-spacing: .03em !important; text-transform: uppercase; white-space: nowrap; color: transparent; -webkit-text-stroke: 1.5px rgba(236,232,225,.07) !important; }
  .aim-agent-pick:not(#vc):not(#es) .ap-art { left: max(0px, calc(50% - 860px)); bottom: -6vh; height: 104vh; width: auto; max-width: none; opacity: .5;
    -webkit-mask: linear-gradient(90deg, transparent, #000 18%, #000 60%, transparent 92%); mask: linear-gradient(90deg, transparent, #000 18%, #000 60%, transparent 92%); }
  .aim-agent-pick:not(#vc):not(#es) .ap-plane-a { right: -6%; top: -12%; width: 48%; height: 70%; background: linear-gradient(210deg, rgba(255,70,85,.14), transparent 70%); clip-path: polygon(40% 0, 100% 0, 100% 100%, 0 46%); }
  .aim-agent-pick:not(#vc):not(#es) .ap-plane-b { right: 0; bottom: -10%; width: 40%; height: 60%; background: linear-gradient(330deg, rgba(111,116,255,.16), transparent 70%); clip-path: polygon(100% 18%, 100% 100%, 22% 100%); }
  .aim-agent-pick:not(#vc):not(#es) .ap-ruler { left: 3%; right: 3%; height: 10px; color: rgba(236,232,225,.16); background: repeating-linear-gradient(90deg, currentColor 0 1px, transparent 1px 80px) 0 0/100% 10px no-repeat, repeating-linear-gradient(90deg, currentColor 0 1px, transparent 1px 16px) 0 100%/100% 5px no-repeat; }
  .aim-agent-pick:not(#vc):not(#es) .ap-ruler.is-t { top: 10px; } .aim-agent-pick:not(#vc):not(#es) .ap-ruler.is-b { bottom: 10px; rotate: 180deg; }
  .aim-agent-pick:not(#vc):not(#es) .ap-circ { right: 0; top: 30%; width: 14%; height: 1px; background: #4729bb; }
  .aim-agent-pick:not(#vc):not(#es) .ap-circ::before { content: ""; position: absolute; left: -4px; top: -3px; width: 7px; height: 7px; border-radius: 50%; background: #5b3ee0; }
  .aim-agent-pick:not(#vc):not(#es) .ap-top { position: absolute; left: clamp(24px, 4vw, 80px); right: clamp(24px, 4vw, 80px); top: clamp(28px, 5vh, 56px); display: flex; align-items: center; gap: 18px; pointer-events: none;
    font: 600 11px/1 var(--es-head) !important; letter-spacing: .38em !important; text-transform: uppercase; color: var(--vc-paper-dim, rgba(236,232,225,.62)); }
  .aim-agent-pick:not(#vc):not(#es) .ap-top b { --es-head: var(--vc-display); font: 700 13px/1 var(--vc-display) !important; letter-spacing: .08em !important; color: var(--vc-coral, #ff4655); }
  .aim-agent-pick:not(#vc):not(#es) .ap-top b::after { content: "//"; margin-left: .7em; opacity: .55; }
  .aim-agent-pick:not(#vc):not(#es) .ap-top i { flex: 1; height: 9px; background: linear-gradient(rgba(236,232,225,.22) 0 0) 0 50%/100% 1px no-repeat, repeating-linear-gradient(90deg, rgba(236,232,225,.22) 0 1px, transparent 1px 12px) 0 100%/100% 4px no-repeat; }
  .aim-agent-pick:not(#vc):not(#es) .ap-top em { font-style: normal; color: var(--vc-gold, #c6b072); }
  .aim-agent-pick:not(#vc):not(#es) .ap-top .ap-dot { width: 7px; height: 7px; border-radius: 50%; background: var(--vc-teal, #3dd5b0); box-shadow: 0 0 0 3px rgba(61,213,176,.18); }
  .aim-agent-pick:not(#vc):not(#es) .ap-ix { --es-head: var(--vc-display); font: 700 13px/1 var(--vc-display) !important; letter-spacing: .06em !important; color: var(--vc-coral, #ff4655); }
  .aim-agent-pick:not(#vc):not(#es) .ap-card .ap-role-c { --es-head: var(--vc-font-cond); position: absolute; z-index: 2; left: 0; right: 0; bottom: calc(var(--chev) + 40px); font: 600 10px/1 var(--vc-font-cond) !important; letter-spacing: .26em !important; text-transform: uppercase; color: var(--vc-paper-dim, rgba(236,232,225,.62)); opacity: 0; transition: opacity 120ms linear; }
  .aim-agent-pick:not(#vc):not(#es) .ap-card:is(:hover, .is-focus) .ap-role-c { opacity: 1; }
  .aim-agent-pick:not(#vc):not(#es) .ap-card.is-on .ap-role-c { display: none; }
  .aim-agent-pick:not(#vc):not(#es)[hidden] { display: none; }
  .aim-agent-pick:not(#vc):not(#es) .ap-panel { position: relative; z-index: 1; width: min(1320px, calc(100vw - 48px)); display: grid; grid-template-columns: minmax(280px, 1fr) 2.4fr; gap: 28px 40px; align-items: end; }
  .aim-agent-pick:not(#vc):not(#es) .ap-info { align-self: stretch; display: flex; flex-direction: column; justify-content: flex-end; padding-bottom: 34px; position: relative; }
  .aim-agent-pick:not(#vc):not(#es) .ap-info::before { content: ""; position: absolute; left: -24px; top: 6px; width: 6px; height: 110px; background: var(--vc-coral, #ff4655); clip-path: polygon(0 0, 100% 6px, 100% 100%, 0 calc(100% - 6px)); }
  .aim-agent-pick:not(#vc):not(#es) .ap-kick { display: flex; align-items: center; gap: .9em; font: 600 11px/1 var(--es-head) !important; letter-spacing: .42em !important; text-transform: uppercase; color: var(--vc-coral, #ff4655); }
  .aim-agent-pick:not(#vc):not(#es) .ap-kick b { --es-head: var(--vc-display); font: 700 13px/1 var(--vc-display) !important; letter-spacing: .08em !important; }
  .aim-agent-pick:not(#vc):not(#es) .ap-big { --es-head: var(--vc-display); margin: 10px 0 0 -.03em; font: 900 120px/.8 var(--vc-display) !important; text-transform: uppercase; color: var(--vc-paper, #ece8e1); }
  .aim-agent-pick:not(#vc):not(#es) .ap-role { margin: 14px 0 18px; font: 600 12px/1 var(--es-head) !important; letter-spacing: .34em !important; text-transform: uppercase; color: var(--vc-gold, #c6b072); }
  .aim-agent-pick:not(#vc):not(#es) .ap-kit { display: grid; gap: 6px; max-width: 380px; }
  .aim-agent-pick:not(#vc):not(#es) .ap-kit > span { display: flex; align-items: center; gap: 12px; min-height: 34px; padding: 0 12px; font: 600 13px/1 var(--es-head) !important; letter-spacing: .16em !important; text-transform: uppercase;
    background: linear-gradient(90deg, rgba(236,232,225,.07), transparent); box-shadow: inset 2px 0 0 var(--vc-line-2, rgba(236,232,225,.22)); }
  .aim-agent-pick:not(#vc):not(#es) .ap-kit .ap-ix { margin-left: auto; }
  .aim-agent-pick:not(#vc):not(#es) .ap-kit i { --es-head: var(--vc-font-cond); min-width: 26px; padding: 4px 6px; text-align: center; font: 600 11px/1 var(--vc-font-cond) !important; font-style: normal; letter-spacing: .06em !important; color: var(--vc-navy, #0f1923); background: var(--vc-paper, #ece8e1); }
  .aim-agent-pick:not(#vc):not(#es) .ap-foot { margin-top: 18px; display: flex; flex-wrap: wrap; gap: 6px 14px; font: 600 11px/1 var(--es-head) !important; letter-spacing: .16em !important; text-transform: uppercase; color: var(--vc-paper-dim, rgba(236,232,225,.62)); }
  .aim-agent-pick:not(#vc):not(#es) .ap-foot kbd { --es-head: var(--vc-font-cond); margin-right: 6px; padding: 3px 6px; letter-spacing: .06em !important; font: 600 10px/1 var(--vc-font-cond) !important; color: var(--vc-paper, #ece8e1); box-shadow: inset 0 0 0 1px var(--vc-line-2, rgba(236,232,225,.22)); }
  .aim-agent-pick:not(#vc):not(#es) .ap-list { display: grid; grid-template-columns: repeat(var(--n), 1fr); gap: 10px; align-items: end; }
  .aim-agent-pick:not(#vc):not(#es) .ap-card { --chev: 22px; --edge: rgba(236,232,225,.16); position: relative; display: block; height: clamp(250px, 34vh, 380px); padding: 0; border: 0; cursor: pointer; color: inherit; font: inherit !important; text-align: center; overflow: hidden;
    background: linear-gradient(180deg, #16212b, #080d13); clip-path: polygon(0 0, 100% 0, 100% calc(100% - var(--chev)), 50% 100%, 0 calc(100% - var(--chev)));
    transition: transform 160ms var(--vc-ease, ease-out); }
  .aim-agent-pick:not(#vc):not(#es) .ap-card::before { content: ""; position: absolute; inset: 0; z-index: 3; pointer-events: none;
    background: linear-gradient(var(--edge) 0 0) 0 0/100% 2px no-repeat, linear-gradient(var(--edge) 0 0) 0 0/2px calc(100% - var(--chev)) no-repeat, linear-gradient(var(--edge) 0 0) 100% 0/2px calc(100% - var(--chev)) no-repeat,
      linear-gradient(to top right, transparent calc(50% - 2px), var(--edge) 0 calc(50% + 1px), transparent 0) 0 100%/50.5% var(--chev) no-repeat,
      linear-gradient(to bottom right, transparent calc(50% - 1px), var(--edge) 0 calc(50% + 2px), transparent 0) 100% 100%/50.5% var(--chev) no-repeat; }
  .aim-agent-pick:not(#vc):not(#es) .ap-card::after { content: ""; position: absolute; inset: 0; z-index: 1; background: linear-gradient(0deg, rgba(255,70,85,.5), rgba(255,70,85,.08) 45%, transparent 70%); opacity: 0; transition: opacity 120ms linear; }
  .aim-agent-pick:not(#vc):not(#es) .ap-face { position: absolute; inset: 0; width: 100%; height: 100%; object-fit: cover; object-position: 50% 0; opacity: .55; filter: grayscale(.6); transition: opacity 120ms linear, transform 200ms var(--vc-ease, ease-out); }
  .aim-agent-pick:not(#vc):not(#es) .ap-name { --es-head: var(--vc-display); position: absolute; z-index: 2; left: 0; right: 0; bottom: calc(var(--chev) + 12px); font: 700 24px/1 var(--vc-display) !important; letter-spacing: .04em !important; text-transform: uppercase; color: var(--vc-paper, #ece8e1); }
  .aim-agent-pick:not(#vc):not(#es) .ap-key { --es-head: var(--vc-font-cond); position: absolute; z-index: 2; left: 8px; top: 8px; min-width: 18px; padding: 3px 5px; font: 600 10px/1 var(--vc-font-cond) !important; color: var(--vc-paper, #ece8e1); background: rgba(9,12,19,.7); box-shadow: inset 0 0 0 1px var(--vc-line-2, rgba(236,232,225,.22)); }
  .aim-agent-pick:not(#vc):not(#es) .ap-badge { --es-head: var(--vc-font-cond); position: absolute; z-index: 4; left: 50%; bottom: calc(var(--chev) + 40px); transform: translateX(-50%); display: grid; place-items: center; height: 20px; padding: 0 13px; font: 600 10px/1 var(--vc-font-cond) !important; letter-spacing: .2em !important; text-transform: uppercase; color: var(--vc-navy, #0f1923);
    background: var(--vc-gold, #c6b072); clip-path: polygon(8px 0, calc(100% - 8px) 0, 100% 50%, calc(100% - 8px) 100%, 8px 100%, 0 50%); }
  .aim-agent-pick:not(#vc):not(#es) .ap-card:hover, .aim-agent-pick:not(#vc):not(#es) .ap-card.is-focus { --edge: var(--vc-paper, #ece8e1); transform: translateY(-10px); }
  .aim-agent-pick:not(#vc):not(#es) .ap-card:is(:hover, .is-focus)::after { opacity: 1; }
  .aim-agent-pick:not(#vc):not(#es) .ap-card:is(:hover, .is-focus) .ap-face { opacity: 1; filter: none; transform: scale(1.06); }
  .aim-agent-pick:not(#vc):not(#es) .ap-card.is-on { --edge: var(--vc-gold, #c6b072); }
  .aim-agent-pick:not(#vc):not(#es) .ap-card.is-on .ap-face { opacity: .9; filter: none; }
  .aim-agent-pick:not(#vc):not(#es) .ap-card:active { transform: translateY(-6px) scale(.98); }
  @keyframes ap-in { from { opacity: 0; transform: translateY(18px); } }
  @keyframes ap-left { from { opacity: 0; transform: translateX(-22px); } }
  @keyframes ap-fade { from { opacity: 0; } }
  @keyframes ap-right { from { opacity: 0; transform: translateX(30px); } }
  @keyframes ap-draw { from { clip-path: inset(0 100% 0 0); } to { clip-path: inset(0 0 0 0); } }
  @keyframes ap-wipe { from { clip-path: polygon(0 0, 0 0, -12% 100%, -12% 100%); } to { clip-path: polygon(0 0, 112% 0, 100% 100%, -12% 100%); } }
  @keyframes ap-word { from { clip-path: polygon(0 0, 0 0, -20% 100%, -20% 100%); transform: translateX(-14px); } to { clip-path: polygon(0 -10%, 130% -10%, 110% 110%, -20% 110%); transform: none; } }
  @media (prefers-reduced-motion: no-preference) {
    /* r9 motion: a layered entrance, ~600 ms, skippable (a click or key ends it, vc-ui/motion.js): backdrop fade, the art plane
       wipes in on a slant, the art slides in, the header rule draws, name / role / kit step in, then the agent cards rise. */
    html:not([data-vc-motion=off]) .aim-agent-pick:not(#vc):not(#es).is-intro { animation: ap-fade 120ms linear backwards; }
    html:not([data-vc-motion=off]) .aim-agent-pick:not(#vc):not(#es).is-intro .ap-bg { animation: ap-wipe 300ms var(--vc-ease-snap, ease) backwards; }
    html:not([data-vc-motion=off]) .aim-agent-pick:not(#vc):not(#es).is-intro .ap-art { animation: ap-left 440ms var(--vc-ease, ease-out) 90ms backwards; }
    html:not([data-vc-motion=off]) .aim-agent-pick:not(#vc):not(#es).is-intro .ap-ghost { animation: ap-right 440ms var(--vc-ease, ease-out) 140ms backwards; }
    html:not([data-vc-motion=off]) .aim-agent-pick:not(#vc):not(#es).is-intro .ap-top { animation: ap-draw 320ms var(--vc-ease-snap, ease) 100ms backwards; }
    html:not([data-vc-motion=off]) .aim-agent-pick:not(#vc):not(#es).is-intro .ap-info > * { animation: ap-left 260ms var(--vc-ease, ease-out) calc(150ms + min(sibling-index(), 6) * 40ms) backwards; }
    html:not([data-vc-motion=off]) .aim-agent-pick:not(#vc):not(#es).is-intro .ap-big { animation: ap-word 340ms var(--vc-ease-snap, ease) 170ms backwards; }
    html:not([data-vc-motion=off]) .aim-agent-pick:not(#vc):not(#es).is-intro .ap-card { animation: ap-in 240ms var(--vc-ease, ease-out) calc(210ms + min(var(--i), 9) * 26ms) backwards; }
  }
  html[data-vc-motion=off] .aim-agent-pick:not(#vc):not(#es) :is(.ap-card, .ap-face) { transition: none; }
  .aim-agent-toast { --es-head: var(--vc-display); position: fixed; left: 50%; top: 18%; transform: translateX(-50%); z-index: 2147483001; pointer-events: none;
    background: rgba(15,25,35,.94); box-shadow: inset 3px 0 0 var(--vc-coral, #ff4655), inset 0 0 0 1px rgba(236,232,225,.12); color: var(--vc-paper, #f4f5f7);
    font: 800 20px/1 var(--vc-display) !important; letter-spacing: .06em !important; text-transform: uppercase; padding: 11px 18px 11px 20px; transition: opacity .3s; }
  @media (max-width: 900px) { .aim-agent-pick:not(#vc):not(#es) .ap-panel { grid-template-columns: 1fr; } .aim-agent-pick:not(#vc):not(#es) .ap-card { height: 200px; } }
  @media (max-height: 820px) { .aim-agent-pick:not(#vc):not(#es) .ap-big { font-size: 88px !important; } .aim-agent-pick:not(#vc):not(#es) .ap-ghost { font-size: 260px !important; } }`;

  // Kit keys are the player's own bindings (Settings > Controls > agent tabs); plain text passes through.
  const KEY_DEFAULTS = { tailwind: "KeyE", updraft: "KeyQ", cloudburst: "KeyC", bladestorm: "KeyX", highGear: "KeyE", headhunter: "KeyQ", tourdeforce: "KeyX",
    reynaDevour: "KeyQ", reynaDismiss: "KeyE", isoDoubleTap: "KeyE", razeBlastPack: "KeyQ", razeShowstopper: "KeyX",
    cypherTrapwire: "KeyC", cypherCage: "KeyQ", cypherSpycam: "KeyE" };
  const KEY_OLD = { reynaDevour: "updraft", reynaDismiss: "tailwind", isoDoubleTap: "tailwind", razeBlastPack: "updraft", razeShowstopper: "bladestorm",
    cypherTrapwire: "cloudburst", cypherCage: "updraft", cypherSpycam: "tailwind" };
  const KEY_NAMES = { Mouse0: "M1", Mouse1: "M3", Mouse2: "M2", Mouse3: "M4", Mouse4: "M5", WheelUp: "Wheel up", WheelDown: "Wheel down", Space: "Space", ShiftLeft: "Shift", ShiftRight: "Shift", ControlLeft: "Ctrl", ControlRight: "Ctrl", AltLeft: "Alt", AltRight: "Alt", Tab: "Tab", CapsLock: "Caps" };
  function keyLabel(action) {
    if (!(action in KEY_DEFAULTS)) return action;
    // The save first (window.__aimKeybinds is the map from when the game loaded and misses later rebinds);
    // an old save without Reyna / Iso / Raze keys still has the Jett key they used (KEY_OLD).
    let binds = null;
    try { const saved = JSON.parse(localStorage.getItem("al-keybinds-v1") ?? "null"); if (saved) binds = Array.isArray(saved[action]) ? saved[action] : Array.isArray(saved[KEY_OLD[action]]) ? saved[KEY_OLD[action]] : null; } catch {}
    binds ??= window.__aimKeybinds?.[action] ?? [KEY_DEFAULTS[action], null];
    const code = binds.find((k) => typeof k === "string");
    return code ? window.__aimKeyNames?.[code] ?? KEY_NAMES[code] ?? code.replace(/^Key|^Digit|^Numpad/, "") : "unbound";
  }

  let root = null, focus = 0, toastTimer = 0;
  const el = (tag, cls, text) => { const n = document.createElement(tag); if (cls) n.className = cls; if (text != null) n.textContent = text; return n; };

  function build() {
    const style = el("style"); style.id = "aim-agent-pick-css"; style.textContent = css; document.head.appendChild(style);
    root = el("div", "aim-agent-pick"); root.hidden = true; root.setAttribute("role", "dialog"); root.setAttribute("aria-label", "Pick your agent");
    root.addEventListener("mousedown", (e) => { if (e.target === root) close(); });
    document.body.appendChild(root);
  }
  function info(i) {
    const agents = roster(), a = agents[i], box = root && root.querySelector(".ap-info");
    if (!a || !box) return;
    box.querySelector(".ap-big").textContent = a.name;
    const kk = box.querySelector(".ap-kick"); if (kk && kk.children.length > 2) { kk.children[0].textContent = String(i + 1).padStart(2, "0"); kk.children[2].textContent = "Agent " + (i + 1) + " of " + agents.length; }
    const art = root.querySelector(".ap-art"), src = "/local/loading/agents/" + a.id + ".webp";
    if (art && art.getAttribute("src") !== src) { art.style.visibility = ""; art.setAttribute("src", src); }
    const ghost = root.querySelector(".ap-ghost"); if (ghost) ghost.textContent = a.name;
    box.querySelector(".ap-role").textContent = a.role + (a.id === read() ? " · Playing" : "");
    const kit = box.querySelector(".ap-kit"); kit.textContent = "";
    a.kit.forEach(([key, what], n) => { const k = el("span"); k.append(el("i", "", keyLabel(key)), document.createTextNode(what), el("b", "ap-ix", String(n + 1).padStart(2, "0"))); kit.append(k); });
  }
  function render() {
    const now = read();
    root.textContent = "";
    const bg = el("div", "ap-bg"); bg.setAttribute("aria-hidden", "true");
    const art = el("img", "ap-art"); art.alt = ""; art.draggable = false; art.addEventListener("error", () => { art.style.visibility = "hidden"; });
    bg.append(el("i", "ap-grid"), el("i", "ap-plane-a"), el("i", "ap-plane-b"), el("span", "ap-ghost"), art, el("i", "ap-ruler is-t"), el("i", "ap-ruler is-b"), el("i", "ap-circ"));
    const top = el("div", "ap-top"); top.setAttribute("aria-hidden", "true");
    const agents = roster(), cur = agents.find((a) => a.id === now);
    top.append(el("b", "", "05"), el("span", "", "Agent select"), el("i"), el("span", "ap-dot"), el("span", "", "Playing " + (cur ? cur.name : "")), el("em", "", "Lock in restarts the round"));
    root.append(bg, top);
    const panel = el("div", "ap-panel");
    const side = el("div", "ap-info");
    const kick = el("div", "ap-kick"); kick.append(el("b", "", String(focus + 1).padStart(2, "0")), el("span", "", "//"), el("span", "", "Agent " + (focus + 1) + " of " + agents.length));
    const foot = el("div", "ap-foot");
    for (const [k, t] of [["1-" + agents.length, "Pick"], ["\u2190 \u2192", "Browse"], ["Enter", "Lock in"], ["Esc", "Close"]]) { const f = el("span"); f.append(el("kbd", "", k), document.createTextNode(t)); foot.append(f); }
    side.append(kick, el("div", "ap-big"), el("div", "ap-role"), el("div", "ap-kit"), foot);
    const list = el("div", "ap-list"); list.style.setProperty("--n", String(agents.length));
    agents.forEach((a, i) => {
      const card = el("button", "ap-card" + (a.id === now ? " is-on" : "") + (i === focus ? " is-focus" : ""));
      card.type = "button"; card.style.setProperty("--i", String(i)); card.setAttribute("aria-label", a.name + ", " + a.role);
      const face = el("img", "ap-face"); face.src = a.face; face.alt = ""; face.draggable = false; face.addEventListener("error", () => { face.style.visibility = "hidden"; });
      card.append(face, el("span", "ap-key", String(i + 1)), el("span", "ap-role-c", a.role), el("span", "ap-name", a.name));
      if (a.id === now) card.append(el("span", "ap-badge", "Playing"));
      card.addEventListener("click", () => pick(a.id));
      card.addEventListener("mouseenter", () => { focus = i; for (const [j, c] of [...list.children].entries()) c.classList.toggle("is-focus", j === i); info(i); });
      list.append(card);
    });
    panel.append(side, list);
    root.append(panel);
    info(focus);
  }
  const isOpen = () => !!root && !root.hidden;
  function open() {
    // drill-locks-v1 (16 Dec 2026): the drill's maker locked the agent (native-game-bridge.mjs sets the lock).
    const lock = window.__aimDrillLock?.agent;
    if (lock) { const a = roster().find((x) => x.id === lock); toast(lock === "none" ? "This drill has no agent" : `This drill is locked to ${a ? a.name : lock}`); return; }
    if (!root) build();
    focus = Math.max(0, roster().findIndex((a) => a.id === read()));
    render(); root.hidden = false;
    root.classList.add("is-intro"); clearTimeout(root.__vcIntro); root.__vcIntro = setTimeout(() => root.classList.remove("is-intro"), 760);
  }
  function close() { if (root) root.hidden = true; }
  function toast(text) {
    let t = document.querySelector(".aim-agent-toast");
    if (!t) { t = el("div", "aim-agent-toast"); document.body.appendChild(t); }
    t.textContent = text; t.style.opacity = "1";
    clearTimeout(toastTimer); toastTimer = setTimeout(() => { t.style.opacity = "0"; }, 1800);
  }
  function pick(id) {
    close();
    const agent = roster().find((a) => a.id === id);
    if (!agent || id === read()) return;
    try {
      if (id === "smonk") localStorage.setItem("aim-native-agent", id);
      else {
        if (roster() === nativeAgents) localStorage.removeItem("aim-native-agent");
        localStorage.setItem("aim-agent", id);
      }
    } catch {}
    // The threaded game keeps its own copy of localStorage; send it the new value before restarting.
    try { window.__aimRefreshWorkerPreferences?.(); } catch {}
    const engine = window.__aimDrillPreparation?.engine;
    if (engine && typeof engine.restart === "function") {
      Promise.resolve().then(() => engine.restart()).catch(() => {});
      toast(`Now playing ${agent.name}`);
    } else toast(`${agent.name} from the next round`);
  }
  // In a round (mouse locked) or on its pause screen; never while typing.
  const inGame = () => !!document.pointerLockElement || !!document.querySelector('[class*="al-pause"]');
  const typing = () => /^(INPUT|TEXTAREA|SELECT)$/.test(document.activeElement?.tagName || "") || document.activeElement?.isContentEditable;

  // Capture on window: runs before the game's own key listeners, so N / 1 / 2 / arrows / Enter don't
  // also switch weapons or reach the game while the picker is open.
  // agent-key-v1 (16 Dec 2026): the picker key is Settings > Controls > Training "Change agent" (agentPicker, N by default).
  const pickerKeys = () => {
    try { const saved = JSON.parse(localStorage.getItem("al-keybinds-v1") ?? "null"); if (saved && Array.isArray(saved.agentPicker)) return saved.agentPicker.filter((k) => typeof k === "string"); } catch {}
    return ["KeyN"];
  };
  window.__aimOpenAgentPicker = () => { if (!isOpen()) open(); };
  window.addEventListener("keydown", (e) => {
    if (typing() || e.ctrlKey || e.metaKey || e.altKey) return;
    const code = e.code;
    if (!isOpen()) {
      if (pickerKeys().includes(code) && !e.repeat && inGame()) { e.preventDefault(); e.stopImmediatePropagation(); open(); }
      return;
    }
    const agents = roster(), n = agents.length;
    focus = Math.max(0, Math.min(focus, n - 1));
    const slot = /^(?:Digit|Numpad)([1-9])$/.exec(code);
    let used = true;
    if (pickerKeys().includes(code) || code === "Escape") close();
    else if (slot && Number(slot[1]) <= n) pick(agents[Number(slot[1]) - 1].id);
    else if (code === "ArrowLeft" || code === "ArrowUp") { focus = (focus + n - 1) % n; render(); }
    else if (code === "ArrowRight" || code === "ArrowDown") { focus = (focus + 1) % n; render(); }
    else if (code === "Enter" || code === "NumpadEnter") pick(agents[focus].id);
    else used = false;
    if (used) { e.preventDefault(); e.stopImmediatePropagation(); }
  }, true);
  window.addEventListener("keyup", (e) => {
    if ([...pickerKeys(), "Digit1", "Digit2", "Digit3", "Digit4", "Digit5", "Digit6", "Digit7", "Digit8", "Digit9", "Numpad1", "Numpad2", "Numpad3", "Numpad4", "Numpad5", "Numpad6", "Numpad7", "Numpad8", "Numpad9"].includes(e.code) && (isOpen() || pickerKeys().includes(e.code)) && !typing()) e.stopImmediatePropagation();
  }, true);
  // Leaving the round closes it.
  document.addEventListener("pointerlockchange", () => { if (!document.pointerLockElement && isOpen() && !document.querySelector('[class*="al-pause"]')) close(); });

  // Settings > Controls (lobby page and in-round settings): one tab per agent (Reyna / Iso / Raze since 30 Nov) above the agent
  // sections, so you pick an agent and see only its ability keys. The sections' heading and rows carry
  // data-kb-group (Dc2Dm9E6.js, marker agent-keybinds-v1). No DOM observer: synced shortly after clicks
  // and Enter / Esc only, so it costs nothing during a round. The tab starts on the agent you play.
  const KB_AGENTS = AGENTS.filter((a) => a.kb !== false), AGENT_IDS = KB_AGENTS.map((a) => a.id);
  const kbRead = () => { const v = read(); return AGENT_IDS.includes(v) ? v : "jett"; };
  let kbTab = null;
  const hideRules = AGENT_IDS.flatMap((on) => AGENT_IDS.filter((x) => x !== on).map((x) => '[data-kb-agent="' + on + '"] [data-kb-group="' + x + '"]')).join(",");
  const kbCss = hideRules + ` { display: none !important; }
  .kb-agent-tabs { display: flex; gap: 8px; margin: 18px 0 6px; flex-wrap: wrap; align-items: center; }
  .kb-agent-tabs .kb-at { display: flex; align-items: center; gap: 8px; padding: 6px 14px 6px 6px; cursor: pointer;
    font-family: var(--es-head, "Bahnschrift", "Segoe UI", sans-serif); font-size: 14px; font-weight: 700; letter-spacing: .06em; text-transform: uppercase;
    color: var(--es-soft, #d6d9df); background: var(--es-raised, #171b23); border: 1px solid var(--es-line-2, #343b4a); clip-path: var(--es-slant-sm, none); }
  .kb-agent-tabs .kb-at:hover { border-color: var(--es-red-2, #ff6b77); color: #fff; }
  .kb-agent-tabs .kb-at.is-on { background: var(--es-red-wash, rgba(255,70,85,.14)); border-color: var(--es-red, #ff4655); color: #fff; }
  .kb-agent-tabs .kb-at img { width: 30px; height: 30px; object-fit: cover; background: var(--es-bg, #090b0f); }
  .kb-agent-tabs .kb-at small { font-size: 9px; letter-spacing: .12em; color: #fff; background: var(--es-red, #ff4655); padding: 1px 5px; }
  .kb-agent-tabs .kb-at-note { color: var(--es-muted, #9aa1ae); font-size: 12px; margin-left: 4px; }`;
  function syncControls() {
    const heads = [...document.querySelectorAll("h3[data-kb-group]")].filter((h) => AGENT_IDS.includes(h.dataset.kbGroup));
    if (!heads.length) return;
    if (!document.getElementById("kb-agent-css")) { const s = el("style"); s.id = "kb-agent-css"; s.textContent = kbCss; document.head.appendChild(s); }
    if (!AGENT_IDS.includes(kbTab)) kbTab = kbRead();
    const first = heads[0], host = first.parentElement, playing = read();
    let bar = host.querySelector(":scope > .kb-agent-tabs");
    if (!bar || bar.nextElementSibling !== first) {
      bar?.remove(); bar = el("div", "kb-agent-tabs"); bar.setAttribute("role", "tablist");
      for (const a of KB_AGENTS) {
        const b = el("button", "kb-at"); b.type = "button"; b.dataset.agent = a.id; b.setAttribute("role", "tab");
        const img = el("img"); img.src = a.face; img.alt = ""; img.draggable = false;
        b.append(img, el("span", "", a.name));
        b.addEventListener("click", () => { kbTab = a.id; syncControls(); });
        bar.append(b);
      }
      bar.append(el("span", "kb-at-note", "Pick an agent to see and change its ability keys. Different agents can use the same keys."));
      host.insertBefore(bar, first);
    }
    for (const b of bar.querySelectorAll(".kb-at")) {
      const on = b.dataset.agent === kbTab;
      b.classList.toggle("is-on", on); b.setAttribute("aria-selected", String(on));
      const tag = b.querySelector("small");
      if (b.dataset.agent === playing && !tag) b.append(el("small", "", "Playing"));
      else if (b.dataset.agent !== playing && tag) tag.remove();
    }
    host.dataset.kbAgent = kbTab;
  }
  window.__aimSyncAgentKeybinds = syncControls;
  const soon = () => { setTimeout(syncControls, 30); setTimeout(syncControls, 250); };
  document.addEventListener("click", soon, true);
  document.addEventListener("keydown", (e) => { if (e.key === "Enter" || e.key === "Escape") soon(); }, true);
  soon();
})();
