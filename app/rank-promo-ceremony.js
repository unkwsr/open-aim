// VALORANT Rank Promotion Ceremony (recreated from WBP_Screen_TierPromoCeremony_Modal + Episode5_CompetitiveTierDataTable).
// Exposes window.__aimRankPromo = { play(opts), close(), tiers } for post-match hooks and includes a lobby test trigger.
(() => {
  if (window.__aimRankPromo) return;

  const ASSET_BASE = "/aim-ui/promo/";
  const TIER_ICON = (n) => `${ASSET_BASE}tiers/TX_CompetitiveTier_Large_${n}.png`;

  // Exact Episode 5 CompetitiveTierDataTable rows (Tier 3..27)
  const TIERS = [
    { tier: 3,  id: "iron-1",      division: "IRON",      name: "IRON 1",      color: "#868986", bg: "#828282", icon: 3 },
    { tier: 4,  id: "iron-2",      division: "IRON",      name: "IRON 2",      color: "#868986", bg: "#828282", icon: 4 },
    { tier: 5,  id: "iron-3",      division: "IRON",      name: "IRON 3",      color: "#868986", bg: "#828282", icon: 5 },
    { tier: 6,  id: "bronze-1",    division: "BRONZE",    name: "BRONZE 1",    color: "#A5855D", bg: "#7C5521", icon: 6 },
    { tier: 7,  id: "bronze-2",    division: "BRONZE",    name: "BRONZE 2",    color: "#A5855D", bg: "#7C5521", icon: 7 },
    { tier: 8,  id: "bronze-3",    division: "BRONZE",    name: "BRONZE 3",    color: "#A5855D", bg: "#7C5521", icon: 8 },
    { tier: 9,  id: "silver-1",    division: "SILVER",    name: "SILVER 1",    color: "#BBC3C3", bg: "#D2D2D2", icon: 9 },
    { tier: 10, id: "silver-2",    division: "SILVER",    name: "SILVER 2",    color: "#BBC3C3", bg: "#D2D2D2", icon: 10 },
    { tier: 11, id: "silver-3",    division: "SILVER",    name: "SILVER 3",    color: "#BBC3C3", bg: "#D2D2D2", icon: 11 },
    { tier: 12, id: "gold-1",      division: "GOLD",      name: "GOLD 1",      color: "#ECCF56", bg: "#EEC66A", icon: 12 },
    { tier: 13, id: "gold-2",      division: "GOLD",      name: "GOLD 2",      color: "#ECCF56", bg: "#EEC66A", icon: 13 },
    { tier: 14, id: "gold-3",      division: "GOLD",      name: "GOLD 3",      color: "#ECCF56", bg: "#EEC66A", icon: 14 },
    { tier: 15, id: "platinum-1",  division: "PLATINUM",  name: "PLATINUM 1",  color: "#59A9B6", bg: "#00C7C0", icon: 15 },
    { tier: 16, id: "platinum-2",  division: "PLATINUM",  name: "PLATINUM 2",  color: "#59A9B6", bg: "#00C7C0", icon: 16 },
    { tier: 17, id: "platinum-3",  division: "PLATINUM",  name: "PLATINUM 3",  color: "#59A9B6", bg: "#00C7C0", icon: 17 },
    { tier: 18, id: "diamond-1",   division: "DIAMOND",   name: "DIAMOND 1",   color: "#B489C4", bg: "#763AAF", icon: 18 },
    { tier: 19, id: "diamond-2",   division: "DIAMOND",   name: "DIAMOND 2",   color: "#B489C4", bg: "#763AAF", icon: 19 },
    { tier: 20, id: "diamond-3",   division: "DIAMOND",   name: "DIAMOND 3",   color: "#B489C4", bg: "#763AAF", icon: 20 },
    { tier: 21, id: "ascendant-1", division: "ASCENDANT", name: "ASCENDANT 1", color: "#6AE2B0", bg: "#1C7244", icon: 25 },
    { tier: 22, id: "ascendant-2", division: "ASCENDANT", name: "ASCENDANT 2", color: "#6AE2B0", bg: "#1C7244", icon: 26 },
    { tier: 23, id: "ascendant-3", division: "ASCENDANT", name: "ASCENDANT 3", color: "#6AE2B0", bg: "#1C7244", icon: 27 },
    { tier: 24, id: "immortal-1",  division: "IMMORTAL",  name: "IMMORTAL 1",  color: "#C83238", bg: "#4e0608", icon: 21 },
    { tier: 25, id: "immortal-2",  division: "IMMORTAL",  name: "IMMORTAL 2",  color: "#C83238", bg: "#4e0608", icon: 22 },
    { tier: 26, id: "immortal-3",  division: "IMMORTAL",  name: "IMMORTAL 3",  color: "#C83238", bg: "#4e0608c", icon: 23 },
    { tier: 27, id: "radiant",     division: "RADIANT",   name: "RADIANT",     color: "#FFFFAA", bg: "#6E5820", icon: 24 },
  ];

  // Map enemy-rank ids (iron..radiant) to a representative tier
  const RANK_TO_TIER = {
    iron: 3, bronze: 6, silver: 9, gold: 12, platinum: 15,
    diamond: 18, ascendant: 21, immortal: 26, radiant: 27,
  };

  function resolveTier(opts = {}) {
    if (typeof opts.tier === "number") {
      return TIERS.find((t) => t.tier === opts.tier) || TIERS[TIERS.length - 2];
    }
    if (typeof opts.rank === "string") {
      const key = opts.rank.toLowerCase();
      const byId = TIERS.find((t) => t.id === key);
      if (byId) return byId;
      const mapped = RANK_TO_TIER[key];
      if (mapped) return TIERS.find((t) => t.tier === mapped);
    }
    return TIERS.find((t) => t.tier === 26); // Immortal 3 default
  }

  // Inject styles (exact WBP_Screen_TierPromoCeremony_Modal timing & layout)
  const style = document.createElement("style");
  style.id = "es-rank-promo-style";
  style.textContent = `
.es-promo-root {
  position: fixed;
  inset: 0;
  z-index: 99999;
  display: grid;
  place-items: center;
  background: #1a0c0c;
  overflow: hidden;
  user-select: none;
  font-family: "Tungsten", "DIN Next", "Barlow Condensed", "Arial Narrow", Impact, sans-serif;
}
.es-promo-layer {
  position: absolute;
  inset: 0;
  pointer-events: none;
}
.es-promo-bg-color {
  background:
    radial-gradient(ellipse 85% 65% at 50% 24%, color-mix(in srgb, var(--promo-bg, #9B3630) 92%, #ffffff) 0%, transparent 65%),
    radial-gradient(ellipse 110% 95% at 50% 42%, var(--promo-bg, #9B3630) 0%, color-mix(in srgb, var(--promo-bg, #9B3630) 76%, #140808) 58%, color-mix(in srgb, var(--promo-bg, #9B3630) 58%, #0e0606) 100%);
  opacity: 0;
}
.es-promo-bg-darken {
  background: radial-gradient(ellipse at 50% 42%, transparent 45%, rgba(0, 0, 0, 0.24) 100%);
  opacity: 0;
}
.es-promo-ambient {
  opacity: 0;
  background: url("/aim-ui/promo/T_Flare_Starburst.png") center 42% / 140% 140% no-repeat;
  filter: blur(18px);
  mix-blend-mode: soft-light;
}
.es-promo-gradient-half {
  position: absolute;
  left: 50%;
  top: 50%;
  width: 560px;
  height: 900px;
  transform: translate(-50%, calc(-50% - 30px));
  background: radial-gradient(closest-side, rgba(20, 10, 10, 0.28), rgba(20, 10, 10, 0.1) 55%, transparent 100%);
  opacity: 0;
  pointer-events: none;
}
.es-promo-burst {
  position: absolute;
  left: 50%;
  top: 50%;
  width: 512px;
  height: 512px;
  margin-left: -256px;
  margin-top: -286px;
  object-fit: contain;
  opacity: 0;
  transform: scale(0.3) rotate(0deg);
  mix-blend-mode: screen;
  pointer-events: none;
}
.es-promo-center {
  position: relative;
  display: grid;
  place-items: center;
  width: 100%;
  height: 100%;
  pointer-events: none;
}
/* Header & Subheader */
.es-promo-header-wrap,
.es-promo-subheader-wrap {
  position: absolute;
  left: 50%;
  top: 50%;
  display: inline-grid;
  place-items: center;
  padding: 2px 10px;
}
.es-promo-header-wrap {
  transform: translate(-50%, calc(-50% - 20px));
}
.es-promo-subheader-wrap {
  transform: translate(-50%, calc(-50% + 22px));
}
.es-promo-header-text {
  font-size: 20px;
  font-weight: 500;
  letter-spacing: 5px;
  line-height: 1.2;
  color: #ffffff;
  text-transform: uppercase;
  opacity: 0;
  white-space: nowrap;
}
.es-promo-subheader-text {
  font-size: 15px;
  font-weight: 400;
  letter-spacing: 2.5px;
  line-height: 1.2;
  color: #ffffff;
  text-transform: uppercase;
  opacity: 0;
  white-space: nowrap;
}
/* Horizontal & Vertical Swipe Bars (LeftRight / RightLeft ProgressBars) */
.es-promo-swipe-h {
  position: absolute;
  inset: 0;
  display: flex;
}
.es-promo-swipe-half {
  position: relative;
  flex: 1;
  overflow: hidden;
}
.es-promo-swipe-bar {
  position: absolute;
  inset: 0;
  background: #ffffff;
  opacity: 0;
}
.es-promo-swipe-v {
  position: absolute;
  inset: 0;
  overflow: hidden;
}
/* Rank Icon Stack */
.es-promo-icon-overlay {
  position: absolute;
  left: 50%;
  top: 50%;
  width: 256px;
  height: 256px;
  margin-left: -128px;
  margin-top: -158px;
  display: grid;
  place-items: center;
  opacity: 0;
  transform: scale(5);
}
.es-promo-badge {
  position: relative;
  width: 256px;
  height: 256px;
  object-fit: contain;
}
.es-promo-badge-add {
  position: absolute;
  width: 256px;
  height: 256px;
  object-fit: contain;
  opacity: 0;
  transform: scale(2);
  mix-blend-mode: plus-lighter;
  filter: brightness(1.8);
}
@supports not (mix-blend-mode: plus-lighter) {
  .es-promo-badge-add { mix-blend-mode: screen; }
}
/* Rank Text + Competitive Rank */
.es-promo-rank-wrap {
  position: absolute;
  left: 50%;
  top: 50%;
  transform: translate(-50%, calc(-50% + 145px));
  padding: 0 14px;
  display: inline-grid;
  place-items: center;
}
.es-promo-rank-text {
  font-size: 55px;
  font-weight: 600;
  letter-spacing: 2.5px;
  line-height: 1.05;
  color: var(--promo-color, #FC4849);
  text-transform: uppercase;
  text-shadow: 0 2px 8px rgba(0, 0, 0, 0.18);
  opacity: 0;
  white-space: nowrap;
}
.es-promo-comp-wrap {
  position: absolute;
  left: 50%;
  top: 50%;
  transform: translate(-50%, calc(-50% + 192px));
  padding: 2px 12px;
  display: inline-grid;
  place-items: center;
}
.es-promo-comp-text {
  font-size: 12px;
  font-weight: 400;
  letter-spacing: 4px;
  color: #f4ecea;
  text-transform: uppercase;
  opacity: 0;
  white-space: nowrap;
}
.es-promo-peak {
  position: absolute;
  left: 50%;
  top: 50%;
  transform: translate(-50%, calc(-50% + 235px));
  padding: 5px 14px;
  border: 1px solid rgba(255, 255, 255, 0.22);
  background: rgba(12, 16, 22, 0.72);
  color: #ece8e1;
  font-size: 13px;
  font-weight: 500;
  letter-spacing: 2px;
  text-transform: uppercase;
  opacity: 0;
  white-space: nowrap;
}
/* Close / Continue UI */
.es-promo-actions {
  position: absolute;
  bottom: 38px;
  left: 50%;
  transform: translateX(-50%);
  display: flex;
  align-items: center;
  gap: 12px;
  z-index: 5;
  opacity: 0;
  transition: opacity 0.35s ease;
}
.es-promo-actions.is-ready {
  opacity: 1;
}
.es-promo-continue {
  padding: 10px 28px;
  border: 1px solid rgba(255, 255, 255, 0.3);
  background: rgba(18, 22, 29, 0.85);
  color: #ece8e1;
  font-family: "Arial Narrow", Arial, sans-serif;
  font-size: 13px;
  font-weight: 800;
  letter-spacing: 2.5px;
  text-transform: uppercase;
  cursor: pointer;
}
.es-promo-continue:hover {
  background: #ff4655;
  border-color: #ff4655;
  color: #ffffff;
}
.es-promo-skip {
  position: absolute;
  top: 22px;
  right: 26px;
  z-index: 5;
  padding: 6px 12px;
  border: 1px solid rgba(255, 255, 255, 0.18);
  background: rgba(12, 15, 20, 0.65);
  color: #b7bcc4;
  font-family: Arial, sans-serif;
  font-size: 11px;
  font-weight: 700;
  letter-spacing: 1px;
  text-transform: uppercase;
  cursor: pointer;
}
.es-promo-skip:hover {
  color: #fff;
  border-color: rgba(255, 255, 255, 0.45);
}
/* Lobby test controls */
.es-promo-test-wrap {
  display: inline-flex;
  align-items: center;
  gap: 4px;
  margin-left: 4px;
}
.es-promo-test-select {
  height: 28px;
  padding: 0 6px;
  border: 1px solid #303642;
  background: #12161e;
  color: #d7dce4;
  font: 700 11px/1 Arial, sans-serif;
  cursor: pointer;
  outline: none;
}
.es-promo-test-select:hover, .es-promo-test-select:focus {
  border-color: #ff4655;
}
`;
  document.head.append(style);

  let activeModal = null;
  let activeAudio = null;
  let activeAnimations = [];
  let finishTimer = null;

  function close() {
    if (finishTimer) { clearTimeout(finishTimer); finishTimer = null; }
    for (const a of activeAnimations) { try { a.cancel(); } catch {} }
    activeAnimations = [];
    if (activeAudio) {
      try { activeAudio.pause(); activeAudio.currentTime = 0; } catch {}
      activeAudio = null;
    }
    if (activeModal) {
      const cb = activeModal._onFinish;
      activeModal.remove();
      activeModal = null;
      if (typeof cb === "function") cb();
    }
  }

  function anim(el, keyframes, opts) {
    const a = el.animate(keyframes, { fill: "forwards", ...opts });
    activeAnimations.push(a);
    return a;
  }

  function el(tag, cls, text) {
    const node = document.createElement(tag);
    if (cls) node.className = cls;
    if (text !== undefined) node.textContent = text;
    return node;
  }

  function play(opts = {}) {
    close();
    const tier = resolveTier(opts);
    const placements = !!opts.placements;
    const newPeak = !!opts.newPeak;
    const isImmortalOrRadiant = tier.division === "IMMORTAL" || tier.division === "RADIANT";

    const root = el("div", "es-promo-root");
    root.setAttribute("role", "dialog");
    root.setAttribute("aria-modal", "true");
    root.setAttribute("aria-label", `Rank Promotion: ${tier.name}`);
    root.style.setProperty("--promo-bg", tier.bg);
    root.style.setProperty("--promo-color", tier.color);
    root._onFinish = opts.onFinish || null;

    // Background layers
    const bgColor = el("div", "es-promo-layer es-promo-bg-color");
    const gradientHalf = el("div", "es-promo-gradient-half");
    const bgDarken = el("div", "es-promo-layer es-promo-bg-darken");
    const ambient = el("div", "es-promo-layer es-promo-ambient");

    // Starburst
    const burst = el("img", "es-promo-burst");
    burst.src = `${ASSET_BASE}T_Flare_Starburst.png`;
    burst.alt = "";

    // Center stage
    const center = el("div", "es-promo-center");

    // Header ("CONGRATULATIONS")
    const headerWrap = el("div", "es-promo-header-wrap");
    const headerText = el("div", "es-promo-header-text", "CONGRATULATIONS");
    const headerSwipe = el("div", "es-promo-swipe-h");
    const hLeft = el("div", "es-promo-swipe-half");
    const hRight = el("div", "es-promo-swipe-half");
    const hLeftLR = el("div", "es-promo-swipe-bar");
    const hLeftRL = el("div", "es-promo-swipe-bar");
    const hRightLR = el("div", "es-promo-swipe-bar");
    const hRightRL = el("div", "es-promo-swipe-bar");
    hLeft.append(hLeftLR, hLeftRL);
    hRight.append(hRightLR, hRightRL);
    headerSwipe.append(hLeft, hRight);
    headerWrap.append(headerText, headerSwipe);

    // Subheader ("RANK ACHIEVED!" / "YOU HAVE BEEN PROMOTED!")
    const subWrap = el("div", "es-promo-subheader-wrap");
    const subText = el("div", "es-promo-subheader-text", placements ? "RANK ACHIEVED!" : "YOU HAVE BEEN PROMOTED!");
    const subSwipe = el("div", "es-promo-swipe-h");
    const sLeft = el("div", "es-promo-swipe-half");
    const sRight = el("div", "es-promo-swipe-half");
    const sLeftLR = el("div", "es-promo-swipe-bar");
    const sLeftRL = el("div", "es-promo-swipe-bar");
    const sRightLR = el("div", "es-promo-swipe-bar");
    const sRightRL = el("div", "es-promo-swipe-bar");
    sLeft.append(sLeftLR, sLeftRL);
    sRight.append(sRightLR, sRightRL);
    subSwipe.append(sLeft, sRight);
    subWrap.append(subText, subSwipe);

    // Rank icon stack
    const iconOverlay = el("div", "es-promo-icon-overlay");
    const badge = el("img", "es-promo-badge");
    badge.src = TIER_ICON(tier.icon);
    badge.alt = tier.name;
    const badgeAdd = el("img", "es-promo-badge-add");
    badgeAdd.src = TIER_ICON(tier.icon);
    badgeAdd.alt = "";
    iconOverlay.append(badge, badgeAdd);

    // Rank Name + Vertical Swipe (division name only, no tier numbers)
    const rankWrap = el("div", "es-promo-rank-wrap");
    const rankLabel = tier.division;
    const rankText = el("div", "es-promo-rank-text", rankLabel);
    const rankSwipe = el("div", "es-promo-swipe-v");
    const rankWipeA = el("div", "es-promo-swipe-bar");
    const rankWipeB = el("div", "es-promo-swipe-bar");
    rankSwipe.append(rankWipeA, rankWipeB);
    rankWrap.append(rankText, rankSwipe);

    // Competitive Rank Sub-label + Vertical Swipe
    const compWrap = el("div", "es-promo-comp-wrap");
    const compText = el("div", "es-promo-comp-text", "COMPETITIVE RANK");
    const compSwipe = el("div", "es-promo-swipe-v");
    const compWipeA = el("div", "es-promo-swipe-bar");
    const compWipeB = el("div", "es-promo-swipe-bar");
    compSwipe.append(compWipeA, compWipeB);
    compWrap.append(compText, compSwipe);

    // Optional New Peak Rank banner
    const peakBanner = newPeak ? el("div", "es-promo-peak", "YOUR COMPET REWARD GOT A RANK UPGRADE") : null;

    // Controls
    const skipBtn = el("button", "es-promo-skip", "ESC · Close");
    skipBtn.type = "button";
    skipBtn.addEventListener("click", close);

    const actions = el("div", "es-promo-actions");
    const contBtn = el("button", "es-promo-continue", "Continue");
    contBtn.type = "button";
    contBtn.addEventListener("click", close);
    actions.append(contBtn);

    center.append(headerWrap, subWrap, iconOverlay, rankWrap, compWrap);
    if (peakBanner) center.append(peakBanner);
    root.append(bgColor, gradientHalf, bgDarken, ambient, burst, center, skipBtn, actions);
    document.body.append(root);
    activeModal = root;

    // Audio
    const audioFile = isImmortalOrRadiant ? "UI_Eog_Ceremony_Immortal.wav" : "UI_Eog_Rank_Promotion.wav";
    try {
      activeAudio = new Audio(`${ASSET_BASE}${audioFile}`);
      activeAudio.volume = 0.7;
      activeAudio.play().catch(() => {});
    } catch {}

    // ---- Balanced RankAchieved_Animation timeline (~2.7s full reveal) ----
    // 0.00s - 0.24s: Backdrop fade-in
    anim(bgColor, [{ opacity: 0 }, { opacity: 1 }], { duration: 240, easing: "ease-out" });
    anim(bgDarken, [{ opacity: 0 }, { opacity: 1 }], { duration: 280 });
    anim(ambient, [{ opacity: 0 }, { opacity: 0.22 }], { duration: 280 });

    // 0.16s - 0.66s: Header swipe reveal (center -> outwards)
    anim(hLeftLR, [
      { transform: "scaleX(0)", transformOrigin: "right center", opacity: 1, offset: 0 },
      { transform: "scaleX(1)", transformOrigin: "right center", opacity: 1, offset: 0.45 },
      { transform: "scaleX(1)", transformOrigin: "left center", opacity: 1, offset: 0.5 },
      { transform: "scaleX(0)", transformOrigin: "left center", opacity: 0, offset: 1 },
    ], { delay: 160, duration: 500, easing: "cubic-bezier(0.22, 1, 0.36, 1)" });
    anim(hRightLR, [
      { transform: "scaleX(0)", transformOrigin: "left center", opacity: 1, offset: 0 },
      { transform: "scaleX(1)", transformOrigin: "left center", opacity: 1, offset: 0.45 },
      { transform: "scaleX(1)", transformOrigin: "right center", opacity: 1, offset: 0.5 },
      { transform: "scaleX(0)", transformOrigin: "right center", opacity: 0, offset: 1 },
    ], { delay: 160, duration: 500, easing: "cubic-bezier(0.22, 1, 0.36, 1)" });
    anim(headerText, [{ opacity: 0 }, { opacity: 1 }], { delay: 320, duration: 80 });

    // 0.31s - 0.81s: Subheader swipe reveal (center -> outwards)
    anim(sLeftLR, [
      { transform: "scaleX(0)", transformOrigin: "right center", opacity: 1, offset: 0 },
      { transform: "scaleX(1)", transformOrigin: "right center", opacity: 1, offset: 0.45 },
      { transform: "scaleX(1)", transformOrigin: "left center", opacity: 1, offset: 0.5 },
      { transform: "scaleX(0)", transformOrigin: "left center", opacity: 0, offset: 1 },
    ], { delay: 310, duration: 500, easing: "cubic-bezier(0.22, 1, 0.36, 1)" });
    anim(sRightLR, [
      { transform: "scaleX(0)", transformOrigin: "left center", opacity: 1, offset: 0 },
      { transform: "scaleX(1)", transformOrigin: "left center", opacity: 1, offset: 0.45 },
      { transform: "scaleX(1)", transformOrigin: "right center", opacity: 1, offset: 0.5 },
      { transform: "scaleX(0)", transformOrigin: "right center", opacity: 0, offset: 1 },
    ], { delay: 310, duration: 500, easing: "cubic-bezier(0.22, 1, 0.36, 1)" });
    anim(subText, [{ opacity: 0 }, { opacity: 1 }], { delay: 460, duration: 80 });

    // 0.80s - 1.18s: Header & Subheader slide upward with clean spacing above badge
    anim(headerWrap, [
      { transform: "translate(-50%, calc(-50% - 20px))" },
      { transform: "translate(-50%, calc(-50% - 230px))" },
    ], { delay: 800, duration: 350, easing: "cubic-bezier(0.22, 1, 0.36, 1)" });

    anim(subWrap, [
      { transform: "translate(-50%, calc(-50% + 22px))" },
      { transform: "translate(-50%, calc(-50% - 192px))" },
    ], { delay: 860, duration: 350, easing: "cubic-bezier(0.22, 1, 0.36, 1)" });

    // 1.00s - 1.56s: Rank Icon Slam (scale 5 -> 1, opacity 0 -> 1) + GradientHalf
    anim(iconOverlay, [
      { opacity: 0, transform: "scale(5)" },
      { opacity: 1, transform: "scale(1)" },
    ], { delay: 1000, duration: 560, easing: "cubic-bezier(0.16, 1, 0.3, 1)" });

    anim(gradientHalf, [{ opacity: 0 }, { opacity: 0.28 }], { delay: 1270, duration: 450, easing: "ease-out" });

    // 1.30s - 2.42s: Starburst flare & Additive Badge pulse
    anim(burst, [
      { opacity: 0, offset: 0 },
      { opacity: 1, offset: 0.14 },
      { opacity: 0, offset: 1 },
    ], { delay: 1300, duration: 1000, easing: "ease-out" });
    anim(burst, [
      { transform: "scale(0.3) rotate(0deg)" },
      { transform: "scale(2.0) rotate(60deg)" },
    ], { delay: 1300, duration: 1130, easing: "cubic-bezier(0.16, 1, 0.3, 1)" });

    anim(badgeAdd, [
      { opacity: 0, offset: 0 },
      { opacity: 1, offset: 0.18 },
      { opacity: 0, offset: 1 },
    ], { delay: 1390, duration: 710, easing: "ease-out" });
    anim(badgeAdd, [
      { transform: "scale(1)", offset: 0 },
      { transform: "scale(4)", offset: 0.999 },
      { transform: "scale(2)", offset: 1 },
    ], { delay: 1480, duration: 920, easing: "cubic-bezier(0.16, 1, 0.3, 1)" });

    // 1.90s - 2.52s: RankText vertical swipe + fade + scale 0.9 -> 1.0
    anim(rankWipeA, [
      { transform: "scaleY(0)", transformOrigin: "top center", opacity: 1 },
      { transform: "scaleY(1)", transformOrigin: "top center", opacity: 1 },
    ], { delay: 1900, duration: 240, easing: "cubic-bezier(0.22, 1, 0.36, 1)" });
    anim(rankWipeA, [{ opacity: 1 }, { opacity: 0 }], { delay: 2080, duration: 70 });
    anim(rankWipeB, [
      { transform: "scaleY(1)", transformOrigin: "bottom center", opacity: 0 },
      { transform: "scaleY(1)", transformOrigin: "bottom center", opacity: 1, offset: 0.2 },
      { transform: "scaleY(0)", transformOrigin: "bottom center", opacity: 0 },
    ], { delay: 2020, duration: 360 });
    anim(rankText, [{ opacity: 0 }, { opacity: 1 }], { delay: 2080, duration: 70 });
    anim(rankWrap, [
      { transform: "translate(-50%, calc(-50% + 145px)) scale(0.9)" },
      { transform: "translate(-50%, calc(-50% + 145px)) scale(1.0)" },
    ], { delay: 2300, duration: 210, easing: "ease-out" });

    // 2.06s - 2.70s: COMPETITIVE RANK vertical swipe + fade + scale 0.9 -> 1.0
    anim(compWipeA, [
      { transform: "scaleY(0)", transformOrigin: "top center", opacity: 1 },
      { transform: "scaleY(1)", transformOrigin: "top center", opacity: 1 },
    ], { delay: 2060, duration: 240, easing: "cubic-bezier(0.22, 1, 0.36, 1)" });
    anim(compWipeA, [{ opacity: 1 }, { opacity: 0 }], { delay: 2240, duration: 70 });
    anim(compWipeB, [
      { transform: "scaleY(1)", transformOrigin: "bottom center", opacity: 0 },
      { transform: "scaleY(1)", transformOrigin: "bottom center", opacity: 1, offset: 0.2 },
      { transform: "scaleY(0)", transformOrigin: "bottom center", opacity: 0 },
    ], { delay: 2180, duration: 360 });
    anim(compText, [{ opacity: 0 }, { opacity: 0.8 }], { delay: 2240, duration: 70 });
    anim(compWrap, [
      { transform: "translate(-50%, calc(-50% + 192px)) scale(0.9)" },
      { transform: "translate(-50%, calc(-50% + 192px)) scale(1.0)" },
    ], { delay: 2460, duration: 210, easing: "ease-out" });

    if (peakBanner) {
      anim(peakBanner, [{ opacity: 0 }, { opacity: 1 }], { delay: 2560, duration: 210 });
    }

    finishTimer = setTimeout(() => {
      actions.classList.add("is-ready");
    }, 2650);
  }

  document.addEventListener("keydown", (e) => {
    if (e.key === "Escape" && activeModal) {
      e.preventDefault();
      e.stopPropagation();
      close();
    }
  }, true);

  // ---- Lobby Test Button ----
  function mountTestButton() {
    if (!document.body || document.body.classList.contains("al-training-active")) return;
    const bar = document.querySelector(".es-bar");
    if (!bar || bar.querySelector(".es-promo-test-wrap")) return;

    const wrap = el("div", "es-promo-test-wrap");
    const sel = el("select", "es-promo-test-select");
    sel.title = "Pick rank for Rank Up ceremony test";
    for (const t of TIERS) {
      const opt = document.createElement("option");
      opt.value = String(t.tier);
      opt.textContent = t.name;
      if (t.tier === 26) opt.selected = true;
      sel.append(opt);
    }

    const btn = el("button", "es-bar-btn es-promo-test-btn");
    btn.type = "button";
    btn.title = "Preview VALORANT Rank Promotion Ceremony";
    btn.textContent = "Test Rank Up";
    btn.addEventListener("click", () => {
      play({ tier: Number(sel.value) || 26 });
    });

    wrap.append(sel, btn);
    const anchor = bar.querySelector(".es-account-slot");
    bar.insertBefore(wrap, anchor || null);
  }

  if (window.__aimWatchPage) {
    window.__aimWatchPage(() => mountTestButton(), { childList: true, subtree: true });
  } else {
    new MutationObserver(() => mountTestButton()).observe(document.documentElement, { childList: true, subtree: true });
  }
  mountTestButton();

  window.__aimRankPromo = { play, close, tiers: TIERS };
})();
