// Startup screen: covers the lobby while it is still half loaded ("Loading…", 0 tasks)
// and lifts once the page has really finished. Steps follow real page state:
// page started, interface in place, training list filled. Never stays longer than
// MAX_MS, and never shows on later in-page navigation (only on a page load).
//
// Look (vc-ui): the VALORANT client's lobby-load start. Loading navy with a centre dot, the coral mark locking in,
// the wordmark wiping in, gold corner stripes, and a coral strip that fills per real step, with the step underneath.
// Coming back with the Studio's Lobby button (or opening the Creator) the Studio home's wall art sits behind it.
(() => {
  if (window.__aimStartupScreen) return;
  window.__aimStartupScreen = true;
  // creator-loading-v1: the lobby (the app's start page, also reloaded when leaving the Creator) and the Creator
  // page (/studio/) each get this screen while they load. Every other page only gets the cover shown when you
  // open the Creator (window.__aimLoadingCover, below).
  const onLobby = /^\/aim\/?$/.test(location.pathname);
  const onCreator = location.pathname.startsWith("/studio/");
  const MAX_MS = 20000;
  const STABLE_MS = 350;
  const started = performance.now();

  const style = document.createElement("style");
  // vc-ui: the lobby-load clip's first second. Loading navy, a tiny centre dot, the coral mark locking in from two
  // shards, gold client stripes in the corners, a spaced-caps step line and a coral strip that fills per real step.
  // One-shot entries; the only loop is the tiny dot. Fonts/tokens come from vc-ui (with fallbacks for the Creator).
  style.textContent = `
html.es-starting{background:#0f1923}
.es-startup{position:fixed;inset:0;z-index:2147483000;overflow:hidden;isolation:isolate;background:radial-gradient(100% 80% at 50% 45%,#172231 0,#0f1923 62%,#0b121b 100%);color:#ece8e1;font-family:var(--vc-font-cond,"Barlow Semi Condensed","Bahnschrift",sans-serif);transition:opacity .32s linear;cursor:progress;--es-head:var(--vc-font-cond,"Bahnschrift",sans-serif)}
.es-startup *{box-sizing:border-box}
.es-startup.is-done{opacity:0;pointer-events:none;transition:opacity .26s linear .14s}
.es-startup .su-exit{position:absolute;top:-10%;bottom:-10%;left:0;width:34%;z-index:5;pointer-events:none;background:linear-gradient(90deg,transparent,rgba(255,70,85,.0) 10%,#ff4655 10% 84%,#ece8e1 84% 88%,transparent 88%);transform:translateX(-120%) skewX(-14deg);visibility:hidden}
.es-startup.is-done .su-exit{visibility:visible;animation:su-exit .42s cubic-bezier(.7,0,.2,1) both}
@keyframes su-exit{to{transform:translateX(420%) skewX(-14deg)}}
.es-startup.is-done .su-c{transform:scale(1.06);opacity:0;transition:transform .32s cubic-bezier(.16,1,.3,1),opacity .2s linear}
body:has(.al-wkload,.tl-wait) .es-startup.su-launch{display:none}
.es-startup .su-dots{position:absolute;inset:0;background:radial-gradient(circle,rgba(236,232,225,.07) 1.2px,transparent 1.6px) 0 0/28px 28px;-webkit-mask:radial-gradient(70% 60% at 50% 50%,#000,transparent);mask:radial-gradient(70% 60% at 50% 50%,#000,transparent)}
.es-startup .su-dot{position:absolute;left:50%;top:50%;width:4px;height:4px;margin:-2px 0 0 -2px;background:#ece8e1;animation:su-blink 1.2s steps(2,end) infinite}
.es-startup .su-stripe{position:absolute;width:300px;height:300px;background:linear-gradient(135deg,transparent calc(50% - 9px),#c6b072 0 calc(50% - 4px),transparent 0 calc(50% + 4px),#c6b072 0 calc(50% + 9px),transparent 0);animation:su-in .7s cubic-bezier(.16,1,.3,1) .45s backwards}
.es-startup .su-stripe.tl{left:-80px;top:-80px;--x:-60px}
.es-startup .su-stripe.br{right:-80px;bottom:-80px;--x:60px}
.es-startup .su-wedge{position:absolute;width:260px;height:260px;background:#0a0d16;animation:su-in .6s cubic-bezier(.16,1,.3,1) .35s backwards}
.es-startup .su-wedge.tl{left:0;top:0;clip-path:polygon(0 0,100% 0,0 100%);--x:-40px}
.es-startup .su-wedge.br{right:0;bottom:0;clip-path:polygon(100% 0,100% 100%,0 100%);--x:40px}
.es-startup .su-c{position:absolute;left:50%;top:50%;width:420px;margin-left:-210px;transform:translateY(-58%);display:grid;justify-items:center;gap:18px;text-align:center}
.es-startup .su-mark{position:relative;display:block;width:76px;height:76px;animation:su-markin .74s cubic-bezier(.7,0,.2,1) .06s backwards}
.es-startup .su-mark::before,.es-startup .su-mark::after{content:"";position:absolute;inset:0;background:#ff4655}
.es-startup .su-mark::before{clip-path:polygon(46% 2%,46% 46%,28% 98%,0 98%,0 84%)}
.es-startup .su-mark::after{clip-path:polygon(54% 2%,100% 84%,100% 98%,72% 98%,54% 46%)}
.es-startup .su-word{--es-head:var(--vc-display,"Impact",sans-serif);margin:6px 0 0;font:900 88px/.84 var(--vc-display,"Big Shoulders Display","Impact",sans-serif);letter-spacing:.01em;text-transform:uppercase;color:#ece8e1;--vc-dash:.36em}
.es-startup .su-word span{color:#ff4655}
.es-startup .su-word,.es-startup .su-ghost{font-family:var(--vc-display,"Big Shoulders Display","Impact",sans-serif)!important;font-weight:900!important;font-style:normal!important}
.es-startup .su-kick{display:flex;align-items:center;gap:14px;font:600 12px/1 var(--vc-font-cond,sans-serif);letter-spacing:.3em!important;text-transform:uppercase;color:#c6b072}
.es-startup .su-kick i{width:14px;height:2px;background:#ff4655}
.es-startup .su-bar{position:relative;width:340px;height:22px;margin-top:10px;animation:su-fade .3s linear 1.25s backwards}
.es-startup .su-bar::before{content:"";position:absolute;left:0;right:0;top:50%;height:1px;background:rgba(236,232,225,.18)}
.es-startup .su-bar i{position:absolute;left:0;right:0;top:calc(50% - 2px);height:4px;background:#ff4655;transform-origin:left center;transform:scaleX(var(--p,.08));transition:transform .5s cubic-bezier(.16,1,.3,1)}
.es-startup .su-bar b{position:absolute;top:calc(50% - 4px);width:8px;height:8px;rotate:45deg;background:#0f1923;box-shadow:inset 0 0 0 1px #ece8e1}
.es-startup .su-bar b:nth-of-type(1){left:-4px}.es-startup .su-bar b:nth-of-type(2){right:-4px}
.es-startup .su-step{font:600 11px/1 var(--vc-font-cond,sans-serif);letter-spacing:.32em!important;text-transform:uppercase;color:rgba(236,232,225,.62);animation:su-fade .3s linear 1.3s backwards}
.es-startup .su-edge{position:absolute;left:90px;right:90px;display:flex;justify-content:space-between;font:600 10px/1 var(--vc-font-cond,sans-serif);letter-spacing:.3em!important;text-transform:uppercase;color:#ff4655;opacity:.8;animation:su-fade .4s linear 1.2s backwards}
.es-startup .su-edge.t{top:90px}.es-startup .su-edge.b{bottom:30px}
.es-startup .su-edge b{font:900 10px/1 var(--vc-display,sans-serif);letter-spacing:.08em;margin-right:1em}
.es-startup.su-studio .su-word{font-size:64px}
.es-startup.su-studio .su-art{display:none}
.es-startup .sw-wall{position:absolute;inset:0;width:100%;height:100%;z-index:-1;opacity:.75}
.es-startup .su-art{position:absolute;inset:0;z-index:-1;background:url("/local/loading/maps/triad.cover.webp") center 40%/cover no-repeat;opacity:.16;-webkit-mask:radial-gradient(75% 70% at 50% 45%,#000 20%,transparent 80%);mask:radial-gradient(75% 70% at 50% 45%,#000 20%,transparent 80%);animation:su-fade 1s linear .2s backwards}
.es-startup .su-sh{position:absolute;pointer-events:none;animation:su-fade .8s linear .5s backwards}
.es-startup .su-sh.a{right:0;top:0;width:40%;height:64%;background:linear-gradient(210deg,rgba(255,70,85,.22),rgba(255,70,85,0) 62%);clip-path:polygon(34% 0,100% 0,100% 78%)}
.es-startup .su-sh.b{left:0;bottom:0;width:38%;height:56%;background:linear-gradient(30deg,rgba(111,116,255,.2),rgba(111,116,255,0) 62%);clip-path:polygon(0 22%,66% 100%,0 100%)}
.es-startup .su-ghost{position:absolute;left:50%;top:50%;translate:-50% -54%;font:900 min(30vw,520px)/.8 var(--vc-display,"Big Shoulders Display","Impact",sans-serif);--es-head:var(--vc-display,"Impact",sans-serif);text-transform:uppercase;white-space:nowrap;color:transparent!important;-webkit-text-fill-color:transparent!important;-webkit-text-stroke:1.5px rgba(236,232,225,.07)!important;letter-spacing:-.01em;animation:su-fade .6s linear 1.05s backwards}
.es-startup .su-ghost span{-webkit-text-stroke-color:rgba(255,70,85,.16)}
.es-startup .su-rail{position:absolute;left:0;right:0;top:64px;height:6px;background:linear-gradient(rgba(236,232,225,.14) 0 0) 0 0/100% 1px no-repeat,repeating-linear-gradient(90deg,rgba(236,232,225,.2) 0 1px,transparent 1px 50px) 0 0/100% 6px no-repeat,repeating-linear-gradient(90deg,rgba(236,232,225,.08) 0 1px,transparent 1px 10px) 0 0/100% 3px no-repeat;transform-origin:left center;animation:su-grow .8s cubic-bezier(.7,0,.2,1) .15s backwards}
.es-startup .su-ruler{position:absolute;top:120px;bottom:120px;width:10px;color:rgba(236,232,225,.14);background:repeating-linear-gradient(180deg,currentColor 0 1px,transparent 1px 50px) 0 0/10px 100% no-repeat,repeating-linear-gradient(180deg,currentColor 0 1px,transparent 1px 10px) 0 0/5px 100% no-repeat;animation:su-fade .6s linear .6s backwards}
.es-startup .su-ruler.l{left:8px}.es-startup .su-ruler.r{right:8px;transform:scaleX(-1)}
.es-startup .su-tr{position:absolute;pointer-events:none;animation:su-fade .5s linear .8s backwards}
.es-startup .su-tr::after{content:"";position:absolute;width:8px;height:8px;border-radius:50%;background:currentColor}
.es-startup .su-tr.a{left:12%;top:24%;width:calc(38% - 250px);height:18%;color:rgba(111,116,255,.7);background:linear-gradient(currentColor 0 0) 0 0/2px 100% no-repeat,linear-gradient(currentColor 0 0) 0 100%/100% 2px no-repeat}
.es-startup .su-tr.a::after{right:-6px;bottom:-3px}
.es-startup .su-tr.b{right:12%;bottom:22%;width:calc(38% - 250px);height:16%;color:rgba(198,176,114,.6);background:linear-gradient(currentColor 0 0) 100% 0/2px 100% no-repeat,linear-gradient(currentColor 0 0) 0 0/100% 2px no-repeat}
.es-startup .su-tr.b::after{left:-6px;top:-3px}
.es-startup .su-frame{position:absolute;inset:-34px -48px -30px;pointer-events:none;--vc-hud-o:0px;--vc-hud-c:rgba(198,176,114,.8);--vc-hud-dot:#c6b072;--vc-hud-l:22px;--vc-hud-d:.9s}
/* motion v1 sting (<=1.8 s, skippable): glitch mark -> giant masked VAIM in blocks -> it breaks up -> the wordmark's
   dashes assemble -> HUD corners. The vc-* keyframes come from vc-theme.css (absent on the Creator page: those parts
   then just show at rest); the big word's own keyframes live here, so it can never get stuck on screen. */
.es-startup .su-gl{display:block;--vc-fx-d:60ms}
.es-startup .su-word{--vc-fx-d:1.02s}
.es-startup .su-kick{--vc-fx-d:1.16s}
.es-startup .su-mega{position:absolute;left:50%;top:50%;z-index:2;translate:-50% -52%;margin:0;pointer-events:none;white-space:nowrap;--es-head:var(--vc-display,"Impact",sans-serif);
 font:900 min(44vw,820px)/.8 var(--vc-display,"Big Shoulders Display","Impact",sans-serif)!important;letter-spacing:-.01em!important;text-transform:uppercase;
 color:transparent!important;-webkit-text-fill-color:transparent!important;background:linear-gradient(100deg,rgba(236,232,225,.72),rgba(236,232,225,.38) 60%,rgba(236,232,225,.6)),url("/local/loading/maps/triad.cover.webp") 50% 40%/cover;-webkit-background-clip:text;background-clip:text;
 opacity:0;animation:su-mega 1.06s linear .3s both}
/* the reveal is a slanted cut (VALORANT's panel edge) with a coral blade riding the edge in and out, no off-white blocks */
.es-startup .su-mega::after{content:"";position:absolute;top:-6%;bottom:-6%;left:0;width:9%;background:linear-gradient(90deg,#ff4655 0 78%,#ece8e1 78% 86%,#ff4655 86%);transform:translateX(-160%) skewX(-12deg);animation:su-blade 1.06s linear .3s both}
.es-startup .su-mega i{position:absolute;height:.022em;background:#ff4655;transform:scaleX(0);transform-origin:left center;animation:su-dash 1.06s var(--vc-ease-snap,cubic-bezier(.7,0,.2,1)) .3s both}
.es-startup .su-mega i:nth-child(1){left:-.02em;top:-.06em;width:.5em}.es-startup .su-mega i:nth-child(2){right:-.02em;top:-.06em;width:.22em;background:#ece8e1;transform-origin:right center}.es-startup .su-mega i:nth-child(3){left:.2em;bottom:-.08em;width:.9em}
.es-startup .su-hudf{position:absolute;inset:78px 46px 24px;pointer-events:none;--vc-hud-o:0px;--vc-hud-l:26px;--vc-hud-d:.95s;--vc-hud-c:rgba(236,232,225,.5)}
@keyframes su-mega{0%{opacity:0;transform:translate3d(-3%,0,0) scale(1.08);animation-timing-function:cubic-bezier(.16,1,.3,1)}24%{opacity:1}30%,70%{opacity:1;transform:scale(1.02);animation-timing-function:cubic-bezier(.7,0,.2,1)}94%,to{opacity:0;transform:translate3d(4%,0,0) scale(1)}}
@keyframes su-blade{0%{transform:translateX(-160%) skewX(-12deg);animation-timing-function:cubic-bezier(.7,0,.2,1)}28%{transform:translateX(1150%) skewX(-12deg)}29%,69%{transform:translateX(1300%) skewX(-12deg);opacity:0;animation-timing-function:steps(1,end)}70%{transform:translateX(-160%) skewX(-12deg);opacity:1;animation-timing-function:cubic-bezier(.7,0,.2,1)}94%,to{transform:translateX(1300%) skewX(-12deg)}}
@keyframes su-dash{0%,8%{transform:scaleX(0)}30%,72%{transform:none;opacity:1}88%,to{transform:none;opacity:0}}
@keyframes su-markin{0%,50%{transform:scale(1.9)}to{transform:none}}
@keyframes su-drift{from{transform:scale(1.07)}to{transform:scale(1)}}
.es-startup.su-skip *,.es-startup.su-skip *::before,.es-startup.su-skip *::after{animation:none!important}
.es-startup.su-studio .su-mega{display:none}
@keyframes su-grow{from{transform:scaleX(0)}}
@keyframes su-draw{from{clip-path:inset(0 100% 100% 0)}to{clip-path:inset(0 0 0 0)}}
@keyframes su-blink{50%{opacity:.2}}
@keyframes su-in{from{opacity:0;transform:translate3d(var(--x,0),var(--x,0),0)}}
@keyframes su-fade{from{opacity:0}}
@keyframes su-wipe{from{clip-path:inset(0 100% 0 0)}}
@keyframes su-l{from{transform:translate3d(-60%,30%,0);opacity:0}}
@keyframes su-r{from{transform:translate3d(60%,30%,0);opacity:0}}
@keyframes su-lock{0%{transform:scale(1)}30%{transform:scale(1.14)}to{transform:none}}
@media(prefers-reduced-motion:reduce){.es-startup *,.es-startup *::before,.es-startup *::after{animation:none!important;transition:none!important}}
html[data-vc-motion=off] .es-startup *,html[data-vc-motion=off] .es-startup *::before,html[data-vc-motion=off] .es-startup *::after{animation:none!important;transition:none!important}`;
  document.head.append(style);
  const pageStyle = style;

  // Came back with the Studio's Lobby button (studio.js sets this just before leaving).
  let fromStudio = false;
  try { fromStudio = sessionStorage.getItem("aim-from-studio") === "1"; sessionStorage.removeItem("aim-from-studio"); } catch {}
  // drill-launch-screen-v1: the lobby page loaded only to start a drill (Play / Record in the Creator, a review play,
  // a ?pw= drill link). The drill's own loading screen (.al-wkload) follows, so this screen hands over to it as soon
  // as it is up, instead of waiting for the lobby and then showing a second loading screen.
  const fromCreatorPlay = onLobby && /(^|[#&])studio-(play|record)=/.test(location.hash);
  let launching = fromCreatorPlay || (onLobby && /[?&]pw=/.test(location.search));
  try { if (onLobby && sessionStorage.getItem("review-play")) launching = true; } catch {}


  const LOCK = (tag) =>
    '<i class="su-art"></i><i class="su-dots"></i><i class="su-sh a"></i><i class="su-sh b"></i><b class="su-ghost">open<span>V</span>aim</b>' +
    '<i class="su-wedge tl"></i><i class="su-stripe tl"></i><i class="su-wedge br"></i><i class="su-stripe br"></i><i class="su-rail"></i><i class="su-ruler l"></i><i class="su-ruler r"></i>' +
    '<i class="su-tr a"></i><i class="su-tr b"></i><i class="su-dot"></i><i class="su-hudf vc-hud"></i><b class="su-mega" aria-hidden="true">vaim<i></i><i></i><i></i></b>' +
    '<div class="su-edge t"><span><b>01</b>Train every day</span><span>Precision first</span><span><b>02</b>Review · repeat</span></div>' +
    '<div class="su-edge b"><span><b>V26</b>Aim with intent</span><span>Track · flick · switch</span><span><b>03</b>Local only</span></div>' +
    '<i class="su-exit"></i><div class="su-c"><i class="su-frame vc-hud"></i><span class="su-gl vc-glitch-in vc-glitch-gx"><i class="su-mark"></i></span><p class="su-word vc-dash-mark">open<span>V</span>aim</p><div class="su-kick vc-glitch-in"><i></i>' + (tag || "VALORANT Training") + '<i></i></div>' +
    '<div class="su-bar"><i></i><b></b><b></b></div><div class="su-step"></div></div>';
  const CORNER = "";

  // The Studio home's wall art (site/local/workshop-wall.svg), without its big target.
  const STUDIO_WALL = '<svg class="sw-wall" viewBox="0 0 1600 900" preserveAspectRatio="xMidYMid slice" aria-hidden="true"><defs>' +
    '<linearGradient id="sw-base" x2="1" y2="1"><stop stop-color="#08131d"/><stop offset=".55" stop-color="#0b1520"/><stop offset="1" stop-color="#060b11"/></linearGradient>' +
    '<radialGradient id="sw-glow"><stop stop-color="#b62f47" stop-opacity=".16"/><stop offset="1" stop-color="#b62f47" stop-opacity="0"/></radialGradient>' +
    '<pattern id="sw-grid" width="48" height="48" patternUnits="userSpaceOnUse"><path d="M48 0H0V48" fill="none" stroke="#7ba8b7" stroke-opacity=".08" stroke-width="1"/></pattern>' +
    '<linearGradient id="sw-rail"><stop stop-color="#ff6170" stop-opacity="0"/><stop offset=".52" stop-color="#ff6170" stop-opacity=".26"/><stop offset="1" stop-color="#ff6170" stop-opacity="0"/></linearGradient>' +
    '<radialGradient id="sw-vig"><stop offset=".45" stop-color="#05080c" stop-opacity="0"/><stop offset="1" stop-color="#05080c" stop-opacity=".75"/></radialGradient></defs>' +
    '<rect width="1600" height="900" fill="url(#sw-base)"/><rect width="1600" height="900" fill="url(#sw-grid)"/>' +
    '<ellipse cx="800" cy="450" rx="520" ry="380" fill="url(#sw-glow)"/>' +
    '<g fill="none" stroke="url(#sw-rail)" stroke-width="3"><path d="M-80 690 660 270 1215 475 1720 180"/><path d="M-60 785 730 345 1215 565 1710 290"/></g>' +
    '<g fill="#92d1dd" fill-opacity=".45"><circle cx="646" cy="287" r="4"/><circle cx="774" cy="369" r="3"/><circle cx="917" cy="598" r="4"/><circle cx="1432" cy="326" r="3"/></g>' +
    '<path d="M0 854h420M0 865h260M1350 62h250M1460 75h140" stroke="#ff6b78" stroke-opacity=".2" stroke-width="2"/>' +
    '<rect width="1600" height="900" fill="url(#sw-vig)"/></svg>';

  // Shown the moment you open the Creator from the lobby (or anywhere else in the game), so the jump isn't flat:
  // the Creator page then starts on the same screen and lifts it once your drills are on screen.
  // Returns a promise that settles once the cover has been drawn (two frames plus a short gap: its first paint over
  // the busy lobby took 220-300 ms in tests), so the page can be left only after that.
  const drawn = () => new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(() => setTimeout(r, 120))));
  window.__aimLoadingCover = () => {
    if (document.querySelector(".es-startup.su-cover")) return drawn();
    const cover = document.createElement("div");
    cover.className = "es-startup su-studio su-cover";
    cover.setAttribute("role", "status");
    cover.innerHTML = STUDIO_WALL + LOCK("CREATOR");
    cover.querySelector(".su-step").textContent = "Opening the Creator · 1/4";
    document.body.append(cover);
    // If the page is still here after a while (the jump didn't happen), take it away again.
    setTimeout(() => { cover.classList.add("is-done"); setTimeout(() => cover.remove(), 320); }, 9000);
    return drawn();
  };
  const toCreator = (url) => { try { const u = new URL(url, location.href); return u.origin === location.origin && /^\/(studio(\/|$)|aim\/studio(\/|$))/.test(u.pathname); } catch { return false; } };
  if (!onCreator && window.navigation && !window.__aimCreatorNavHook) {
    window.__aimCreatorNavHook = true;
    let letGo = false;
    window.navigation.addEventListener("navigate", (e) => {
      if (letGo || !toCreator(e.destination.url) || e.hashChange || e.downloadRequest) return;
      const ready = window.__aimLoadingCover();
      if (!e.cancelable) return;
      // Hold the jump until the cover is on screen.
      e.preventDefault();
      const url = e.destination.url;
      ready.then(() => { letGo = true; location.assign(url); });
    });
  }
  if (!onLobby && !onCreator) return;

  const root = document.createElement("div");
  root.className = launching ? "es-startup su-launch" : "es-startup";
  root.setAttribute("role", "status");
  root.setAttribute("aria-live", "polite");
  root.setAttribute("aria-label", "Loading");
  const timers = [];

  if (fromStudio || onCreator || fromCreatorPlay) {
    root.classList.add("su-studio");
    root.innerHTML = STUDIO_WALL + LOCK("CREATOR");
  } else {
    root.innerHTML = LOCK(""); // vc-ui: one clean lobby-load start instead of the three map/agent backgrounds
  }
  document.body.append(root);
  document.documentElement.classList.add("es-starting"); // a class, not html:has(...): that restyled the whole page on every element added anywhere
  performance.mark("aim-startup-screen");
  let skipped = false;
  const skip = () => { skipped = true; root.classList.add("su-skip"); };
  // the sting (mark -> big VAIM -> wordmark, ~1.45 s) always plays out on a cold start before the screen lifts,
  // like VALORANT's logo before its loading screen; a key or click skips it. Drill launches never wait for it.
  const shownAt = performance.now(), STING_MS = onLobby && !launching && !fromStudio ? 1450 : 0;
  root.addEventListener("pointerdown", skip);
  addEventListener("keydown", skip, { once: true });

  const TITLES = onCreator ? ["Opening the Creator", "Loading the Creator", "Loading your drills", "Ready"]
    : launching ? ["Opening your drill", "Loading the game", "Loading your drill", "Ready"]
    : ["Starting up", "Loading the interface", "Loading your training list", "Ready"];
  let step = -1;
  function show(n) {
    if (n <= step) return;
    step = n;
    root.querySelector(".su-step").textContent = `${TITLES[Math.min(n, 3)]} · ${Math.min(n + 1, 4)}/4`;
    root.querySelector(".su-bar").style.setProperty("--p", String([0.12, 0.4, 0.72, 1][Math.min(n, 3)]));
  }
  show(0);

  // Still loading while any visible text outside this screen reads "Loading…".
  function stillLoading() {
    for (const el of document.querySelectorAll("body *")) {
      if (el.children.length || root.contains(el)) continue;
      const t = el.textContent.trim();
      if (/^(Loading|加载中|正在加载|로딩|불러오는 중|読み込み中|ロード中|Загрузка)/.test(t) && el.offsetParent) return true;
    }
    return false;
  }

  let quietSince = 0;
  let finished = false;
  let finishSoon = 0;
  function finish() {
    if (finished || finishSoon) return;
    const wait = skipped ? 0 : STING_MS - (performance.now() - shownAt);
    if (wait > 0 && performance.now() - started < MAX_MS) { finishSoon = setTimeout(() => { finishSoon = 0; finish(); }, wait); return; }
    finished = true;
    clearInterval(timer);
    timers.forEach(clearInterval);
    show(3);
    // vc-ui: the lobby (match-lobby.js) and top bar (vc-ui/shell.js) start their lobby-load intro as this screen lifts.
    // the event fires once .is-done is on (before, it fired in the same 180 ms tick just ahead of it, so both listeners
    // still saw the screen up and returned: the lobby-load intro never played at launch and came on the first tab return).
    if (onLobby) window.__aimStartupDone = true;
    const done = () => { if (onLobby) dispatchEvent(new Event("aim-startup-done")); };
    // Handing over to a drill's loading screen: gone at once (the page is busy loading the drill then, and the fade's
    // timers ran up to 4 s late in tests).
    if (launching && document.querySelector(".al-wkload, .tl-wait")) { root.remove(); document.documentElement.classList.remove("es-starting"); setTimeout(done, 0); return; }
    setTimeout(() => {
      root.classList.add("is-done"); document.documentElement.classList.remove("es-starting");
      done();
      // The lobby keeps the style: the Creator cover above uses it later.
      setTimeout(() => { root.remove(); if (onCreator) pageStyle.remove(); }, 320);
    }, 180);
  }

  const timer = setInterval(() => {
    const now = performance.now();
    if (now - started > MAX_MS) return finish();
    if (launching) {
      // Hand over once the drill's loading screen (or the round) is up; if no drill comes (bad code), the lobby
      // shows after it has been ready for 2.5 s.
      if (document.querySelector(".al-wkload, .tl-wait") || document.body.classList.contains("al-training-active")) return finish();
      if (!document.querySelector(".hall-topnav")) return show(1);
      show(2);
      if (!document.querySelector(".hall-root")) { quietSince = 0; return; }
      if (!quietSince) quietSince = now;
      else if (now - quietSince >= 2500) finish();
      return;
    }
    // Creator: its home (.library) or a drill opened straight away (.editor) is on screen and nothing reads "Loading…".
    if (!document.querySelector(onCreator ? "#app > *" : ".hall-topnav")) return show(1);
    show(2);
    // creator-vc-v1: the Creator draws its home at once with its own loading line (and the editor shows its own map
    // loading), so only the lobby waits for "Loading…" texts. Waiting on the editor's 3D status kept this screen up.
    if (!document.querySelector(onCreator ? ".library, .editor" : ".hall-root") || (!onCreator && stillLoading())) {
      quietSince = 0;
      return;
    }
    if (!quietSince) quietSince = now;
    else if (now - quietSince >= STABLE_MS) finish();
  }, 100);
})();
