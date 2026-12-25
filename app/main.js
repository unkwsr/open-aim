// flyable-option-removed-v1
// Desktop wrapper for the offline open-aim game.
// Serves the site folder on 127.0.0.1:8000 exactly like aim_offline.py and
// opens http://localhost:8000/aim in a window.
const { app, BrowserWindow, Menu, dialog, ipcMain, screen, session, shell } = require("electron");
const fs = require("fs");
const http = require("http");
const path = require("path");
const crypto = require("crypto");
const backups = require("./backups");
const studio = require("./studio-store");
const communityFeed = require("./community-feed");

// Test copy: when run from source (every Start Test Game launcher), keep player data and backups in
// test-data/ and use port 8137, separate from the real game.
// upgrade-safety-v1 (14 Nov 2026): an installed build never does this. It must use the same data
// folder (%APPDATA%\AimTrainer) and port (8000) as 1.3.0, or players updating from 1.3.0 would open a
// game with no settings, drills or history (their data would still be there, but unread).
const TEST_ROOT = path.join(__dirname, "..");
if (!app.isPackaged) {
  process.env.AIM_PROFILE = path.join(TEST_ROOT, "test-data");
  process.env.AIM_PORT = "8137";
}

// Testing only: AIM_PROFILE=<folder> keeps all player data and backups in that folder,
// so test runs never touch the real save.
if (process.env.AIM_PROFILE) {
  app.setPath("appData", process.env.AIM_PROFILE);
  app.setPath("userData", path.join(process.env.AIM_PROFILE, "AimTrainer"));
} else {
  // The program is called openVaim now, but players' settings, drills and sign-in stay in the
  // AimTrainer folder they already have (Windows would otherwise give the new name an empty folder).
  app.setPath("userData", path.join(app.getPath("appData"), "AimTrainer"));
}

// The game is served on port 8000 (8137 in this test copy). If another program uses it,
// start the app with --port=<number> (add it to the shortcut's Target) or set AIM_PORT.
// Settings and training history are saved per port, and Discord sign-in (Community
// Workshop) only works on 8000 and 8137, the two ports registered with Discord.
// From open-aim PR 9 (marker `port-option-v1`).
const DEFAULT_PORT = 8000;
function pickPort() {
  const arg = process.argv.find((a) => a.startsWith("--port="));
  const ok = (v) => { const n = Number(v); return Number.isInteger(n) && n >= 1024 && n <= 65535 ? n : 0; };
  // A bad --port falls back to AIM_PORT (8137 here), then 8000.
  return ok(arg && arg.slice("--port=".length)) || ok(process.env.AIM_PORT) || DEFAULT_PORT;
}
const PORT = pickPort();
const HOST = "127.0.0.1";
const ORIGIN = `http://localhost:${PORT}`;
const START_PATH = "/aim";
const SELF_NAME = "__self__"; // used when a URL path is both a file and a folder

// folder-rename-v1 (14 Nov 2026): base/ = the original open-aim website files (bottom layer);
// site/ = our own rebuilt game, whose files replace base/ files at the same URL path (e.g. a weapon
// skin in site/aim-viewmodel/). Packaged: resources/base + resources/site. Dev: base/ one folder up,
// app/site/. (Were site/ and app/mods/ before.)
const ROOT = app.isPackaged ? process.resourcesPath : path.join(__dirname, "..");
const OUT = path.join(ROOT, "base");
const META_FILE = path.join(ROOT, "site_meta.json");
const MODS = app.isPackaged ? path.join(process.resourcesPath, "site") : path.join(__dirname, "site");

// Same extra types aim_offline.py registers, plus the common ones Python's
// mimetypes module knows.
const MIME = {
  ".js": "text/javascript", ".mjs": "text/javascript", ".wasm": "application/wasm",
  ".ktx2": "image/ktx2", ".glb": "model/gltf-binary", ".gltf": "model/gltf+json",
  ".webmanifest": "application/manifest+json", ".html": "text/html", ".htm": "text/html",
  ".css": "text/css", ".json": "application/json", ".txt": "text/plain", ".xml": "text/xml",
  ".png": "image/png", ".jpg": "image/jpeg", ".jpeg": "image/jpeg", ".gif": "image/gif",
  ".webp": "image/webp", ".avif": "image/avif", ".svg": "image/svg+xml",
  ".ico": "image/vnd.microsoft.icon", ".ogg": "audio/ogg", ".mp3": "audio/mpeg",
  ".wav": "audio/x-wav", ".mp4": "video/mp4", ".webm": "video/webm",
  ".woff": "font/woff", ".woff2": "font/woff2", ".ttf": "font/ttf", ".otf": "font/otf",
  ".bin": "application/octet-stream",
};


// The site's ad loader pulls live ads from an ad network when online. Requests
// outside the local server are blocked, and the empty ad slots are hidden,
// as are the author's contact credit (top-bar Help popup, in-game corner panel).
const HIDE_CSS = `
  .aim-ad-dock, .aim-ad-label, .aim-result-ad, .al-wk-ad-card, .map-ad-anchor,
  body > iframe.map-ad-unit, body > iframe.aim-ad-direct-banner,
  aside.aim-game-credit, details.contact-credit { display: none !important; }
`;

// Restyled in-game menus (compact cards instead of full-screen text).
const UI_CSS = fs.readFileSync(path.join(__dirname, "ui.css"), "utf-8");
// Esports broadcast look for the whole app (lobby, results, HUD, menus, studio).
// vc-ui-v1: one CSS + one JS file per rebuilt area, loaded after openVaim's own (app/vc-ui/<area>.css|js).
const VC_SCREENS = ["icons", "scene", "shell", "lobby", "collection", "drillview", "screens", "career", "ranked", "workshop", "metal", "round", "motion", "replays", "feel"];
// match-lobby-v1: VALORANT Training as one screen (match-lobby.js / match-lobby.css).
const THEME_CSS = ["theme-esports.css", "match-lobby.css", "playlist.css", "workshop-layout.css", "movement-hud.css", "vc-ui/vc-fonts.css", "vc-ui/vc-theme.css", ...VC_SCREENS.map((n) => `vc-ui/${n}.css`), "vc-ui/endscreen.css", "vc-ui/polish.css"].map((f) => fs.readFileSync(path.join(__dirname, f), "utf-8")).join("\n");
// vc-ui-v1: openVaim design system v2 (tokens, kit, decor, bundled OFL fonts) loads after the theme,
// and html[data-vc-native] tells Coach's adapter that this build draws the v2 UI itself (no runtime skin).
const VC_UI_JS = `document.documentElement.setAttribute("data-vc-native", "1");\n` + fs.readFileSync(path.join(__dirname, "vc-ui/vc-choreo.js"), "utf-8");
const drillPlan = require("./drill-plan"); // drill-plan-v1: bot spots for the lobby's drill map
const drill3d = require("./drill-3d"); // workshop-3d-v1: 3D card pictures in the Community Workshop
const DRILL_3D_DIR = () => path.join(app.getPath("userData"), "drill-3d");
// workshop-download-v1 (3 Dec 2026): Community Workshop drills the player downloaded. Each is <userData>/workshop-downloads/
// <code>.json = { item, scene }. They are listed in VALORANT Training (lobby map "My scenarios"), so playlists can use them,
// and their scene is served from disk: playing one costs no workshop read.
const DOWNLOAD_DIR = () => path.join(app.getPath("userData"), "workshop-downloads");
const runLook = require("./run-look.js"); // run-look-v1
let nativeRoundApi = null; // run-replay-v1: native-round.js register() result (run files, Watch)
let downloadedDrills = null; // Map code -> { item, scene, downloaded: true }
function downloads() {
  if (downloadedDrills) return downloadedDrills;
  downloadedDrills = new Map();
  let files = [];
  try { files = fs.readdirSync(DOWNLOAD_DIR()); } catch {}
  for (const f of files) {
    if (!/^[a-f0-9]{16}\.json$/.test(f)) continue;
    try {
      const d = JSON.parse(fs.readFileSync(path.join(DOWNLOAD_DIR(), f), "utf-8"));
      if (d && d.item && d.scene && d.item.shareCode === f.slice(0, 16)) downloadedDrills.set(d.item.shareCode, { item: d.item, scene: d.scene, at: d.at || 0, downloaded: true });
    } catch {}
  }
  return downloadedDrills;
}
const downloadedList = () => [...downloads().values()].sort((a, b) => b.at - a.at);
const MATCH_LOBBY_JS = fs.readFileSync(path.join(__dirname, "match-lobby.js"), "utf-8");
// playlist-v1 (3 Dec 2026): Playlists in the lobby, drills played back to back (playlist.js / playlist.css).
// playlist-mix-v1: drill-catalog.js = every drill from every source, playlist-core.js = the rules without the page.
const PLAYLIST_JS = ["drill-catalog.js", "playlist-core.js", "playlist.js"].map((f) => fs.readFileSync(path.join(__dirname, f), "utf-8")).join("\n;\n");
// workshop-layout-v1 (3 Dec 2026): Community Workshop as "featured + shelves" (workshop-layout.js / .css).
const WORKSHOP_LAYOUT_JS = fs.readFileSync(path.join(__dirname, "workshop-layout.js"), "utf-8");
// Offline only: hides sign-in, leaderboards, cloud sync and the site's play counts.
const OFFLINE_CSS = fs.readFileSync(path.join(__dirname, "offline.css"), "utf-8");
// Moves the lobby sidebar (Quick start, Favorites, Creator, Manual) into the top bar.
const LOBBY_BAR_JS = fs.readFileSync(path.join(__dirname, "lobby-bar.js"), "utf-8");
const FRAME_METER_JS = fs.readFileSync(path.join(__dirname, "frame-meter.js"), "utf-8");
// In-game agent picker (N): Jett or Neon, restarts the round with the pick.
// local-agents-v1: agents extracted from the player's own VALORANT files, only offered while they are there.
const { localAgents, localAgentFile } = require("./local-agents.js");
const LOCAL_AGENT_DIR = require("./custom-skins.js").locations(app).nativeDir;
const COLLECTION_LARGE = "/aim-ui/collection/large/"; // collection-large-v1
const AGENT_PICKER_JS = `window.__aimLocalAgents = ${JSON.stringify(localAgents(LOCAL_AGENT_DIR))};\n` +
  fs.readFileSync(path.join(__dirname, "agent-picker.js"), "utf-8");
// Settings › General › Mouse: "2x zoom (toggle scope)" choice (second click or 2x key only).
const SCOPE_ZOOM_SETTING_JS = fs.readFileSync(path.join(__dirname, "scope-zoom-setting.js"), "utf-8");
const NATIVE_VIDEO_SETTING_JS = fs.readFileSync(path.join(__dirname, "native-video-setting.js"), "utf-8"); // native-video-v1
const AUTO_EQUIP_SETTING_JS = fs.readFileSync(path.join(__dirname, "auto-equip-setting.js"), "utf-8"); // auto-equip-v1
const AUDIO_MIX_JS = fs.readFileSync(path.join(__dirname, "audio-mix.js"), "utf-8"); // audio-mix-v1
const DISCORD_STATUS_SETTING_JS = fs.readFileSync(path.join(__dirname, "discord-status-setting.js"), "utf-8"); // discord-status-v1
const SKIP_DEATH_SETTING_JS = fs.readFileSync(path.join(__dirname, "skip-death-setting.js"), "utf-8"); // skip-death-anim-v1
// Detailed recording wraps every GPU draw and times every tick; enable only for diagnosis.
const FRAME_LOG_ENABLED = process.env.AIM_FRAME_LOG === "1";
const FRAME_LOG_JS = FRAME_LOG_ENABLED ? fs.readFileSync(path.join(__dirname, "frame-log.js"), "utf-8") : "";
// Startup screen over the half-loaded lobby until its training list is in.
const STARTUP_SCREEN_JS = fs.readFileSync(path.join(__dirname, "startup-screen.js"), "utf-8");
// Shared page watcher for the UI scripts below; sleeps while the mouse is locked in a round.
const PAGE_WATCH_JS = fs.readFileSync(path.join(__dirname, "page-watch.js"), "utf-8");
// Keep lobby wheel input native so Chromium can scroll without a JavaScript frame loop.
const VIDEO_SETTINGS_JS = fs.readFileSync(path.join(__dirname, "video-settings.js"), "utf-8");
const CONTENT_API_JS = fs.readFileSync(path.join(__dirname, "content-api.js"), "utf-8"); // on-demand-content-v1
const NATIVE_ROUND_UI_JS = fs.readFileSync(path.join(__dirname, "native-round-ui.js"), "utf-8"); // native-round-v1
// Interface: Performance / Enhanced (Settings > Video > Smoothness).
const INTERFACE_MODE_JS = fs.readFileSync(path.join(__dirname, "interface-mode.js"), "utf-8");
// exit-button-v1: X in the top-right corner of the lobby that closes the app (open-aim PR 11 by s-bawaskar, + confirm).
const EXIT_BUTTON_JS = fs.readFileSync(path.join(__dirname, "exit-button.js"), "utf-8");
// Backups and sensitivity panels opened from the top bar.
const SNIPER_SCOPES_JS = fs.readFileSync(path.join(__dirname,"sniper-scopes.js"),"utf-8");
// has-classes-v1: classes the theme reads in place of costly :has() checks (smooth mouse on slow CPUs).
const HAS_CLASSES_JS = fs.readFileSync(path.join(__dirname, "has-classes.js"), "utf-8");
const FAN_AUDIO_JS = fs.readFileSync(path.join(__dirname,"fan-audio.js"),"utf-8");
const ADVANCED_TRACERS_JS = fs.readFileSync(path.join(__dirname, "advanced-tracers.js"), "utf-8");
let customSkinCatalog;
const LOCAL_CUSTOMIZATION_JS = fs.readFileSync(path.join(__dirname, "local-customization.js"), "utf-8");
// Hit sound: Porphyr or the player's own file; Settings > Audio cards (hit-sound.js).
const HIT_SOUND_JS = fs.readFileSync(path.join(__dirname, "hit-sound.js"), "utf-8");
// Pre-aim aids: Angle marks + Height gauge, drawn from the order overlay (angle-aids.js).
const ANGLE_AIDS_JS = fs.readFileSync(path.join(__dirname, "angle-aids.js"), "utf-8");
// Collection: lobby tab for weapon skins, pre-rendered pictures in site/aim-ui/collection (collection.js).
const COLLECTION_JS = fs.readFileSync(path.join(__dirname, "collection.js"), "utf-8");
const LEADERBOARDS_JS = fs.readFileSync(path.join(__dirname, "leaderboards.js"), "utf-8"); // leaderboards-page-v1
// Target Workshop tab, rebuilt (target-workshop.js; the lobby hands it the tab via aim-target-workshop-rebuild).
const TARGET_WORKSHOP_JS = fs.readFileSync(path.join(__dirname, "target-workshop.js"), "utf-8");
// enemy-rank-v1: rank badge + arrows on the lobby drill cards (enemy-rank-cards.js).
const ENEMY_RANK_CARDS_JS = fs.readFileSync(path.join(__dirname, "enemy-rank-cards.js"), "utf-8");
// buddy-collection-v1 (unkwsr/open-aim PR 50, rank buddies only, 16 Dec 2026): lobby "Buddies" tab to pick
// a gun buddy per weapon (buddy-collection.js) with a 3D preview (site/aim-viewmodel/buddy-preview.mjs).
// Equip saves "es-gun-buddy-<weapon>"; the web 3D reads it in gun-buddy.mjs, the native engine via host settings.
const KEY_LAYOUT_JS = fs.readFileSync(path.join(__dirname, "key-layout.js"), "utf-8"); // key-layout-v1
const BUDDY_COLLECTION_JS = fs.readFileSync(path.join(__dirname, "buddy-collection.js"), "utf-8");
// aim-rush-bots-v1: BOTS < n > row under the rank badge on the Aim Rush Layout 1 / 2 cards (aim-rush-bots-ui.js).
const AIM_RUSH_BOTS_JS = fs.readFileSync(path.join(__dirname, "aim-rush-bots-ui.js"), "utf-8");
const AIMVAL_CARD_JS = fs.readFileSync(path.join(__dirname, "aimval-card.js"), "utf-8"); // aimval-card-v1
const PLAYER_TOOLS_JS = fs.readFileSync(path.join(__dirname, "player-tools.js"), "utf-8");

// The Studio (studio/ folder, served at /studio/) replaces the site's own scenario editor:
// /aim/studio redirects there. studio-launch.js lets the Studio start a drill in the lobby.
const STUDIO_DIR = path.join(__dirname, "studio");
const STUDIO_PATH = "/studio/";
const STUDIO_LAUNCH_JS = fs.readFileSync(path.join(__dirname, "studio-launch.js"), "utf-8");
const COMMUNITY_WORKSHOP_JS = fs.readFileSync(path.join(__dirname, "community-workshop.js"), "utf-8");
const WORKSHOP_3D_JS = fs.readFileSync(path.join(__dirname, "workshop-3d-covers.js"), "utf-8"); // workshop-3d-v1
// From release 1.3.0 (14 Nov 2026): VALORANT settings import and the in-app updater (GitHub releases).
const VALORANT_IMPORT_JS = ["valorant-import.js", "valorant-import-ui.js"]
  .map(name => fs.readFileSync(path.join(__dirname, name), "utf-8")).join("\n");
const VALORANT_IMPORT_CSS = fs.readFileSync(path.join(__dirname, "valorant-import.css"), "utf-8");
const RELEASE_UPDATES_JS = fs.readFileSync(path.join(__dirname, "release-updates-ui.js"), "utf-8");
const RELEASE_UPDATES_CSS = fs.readFileSync(path.join(__dirname, "release-updates.css"), "utf-8");

// Shooting error graph (shooting-error.js). The game's frame loop is served with one extra
// call that hands every shot (its total spread and the spray part) to the graph.
const SHOT_GRAPH_JS = fs.readFileSync(path.join(__dirname, "shooting-error.js"), "utf-8");
// PR #33 (blackflagz): optional Movement & Deadzone HUD + Map color grade (Settings > Video > Stats; off/stock by default).
const MOVEMENT_HUD_JS = fs.readFileSync(path.join(__dirname, "movement-hud.js"), "utf-8");
// App name: "openVaim" in the lobby's top-left and the window title (brand-name.js).
const BRAND_NAME_JS = fs.readFileSync(path.join(__dirname, "brand-name.js"), "utf-8");
// Settings > Language tab (language.js). The translation itself: app/i18n/<code>.json maps the
// game's English lines to that language, and i18n/runtime.js swaps them in on the page. Game
// pages load both at the top of their <head> (LANG_HEAD), before the game starts.
const LANGUAGE_JS = fs.readFileSync(path.join(__dirname, "language.js"), "utf-8");
const LANG_CODES = ["en", "ko", "ja", "zh", "ru", "pt-BR"];
const LANG_PACK = "/_aim_lang/";
const LANG_DIR = path.join(__dirname, "i18n");
const LANG_RUNTIME = fs.readFileSync(path.join(LANG_DIR, "runtime.js"), "utf-8");
const langStrings = new Map();
function stringsFor(code) {
  if (!langStrings.has(code)) {
    let strings = {};
    try { strings = JSON.parse(fs.readFileSync(path.join(LANG_DIR, `${code}.json`), "utf-8")); }
    catch (err) { console.log(`LANGUAGE ${code}: ${err.message}`); }
    langStrings.set(code, strings);
  }
  return langStrings.get(code);
}
const langScripts = new Map();
// css-text-v1 (12 Dec 2026): the stylesheets' own English lines (content: "Score") travel in the pack, since
// insertCSS sheets are not in document.styleSheets, where the translator looks (i18n/css-content.cjs).
const { cssContentRules } = require("./i18n/css-content.cjs");
let langCss = null;
const langCssRules = () => langCss ??= [HIDE_CSS, UI_CSS, THEME_CSS, OFFLINE_CSS, VALORANT_IMPORT_CSS, RELEASE_UPDATES_CSS]
  .map(cssContentRules).filter(Boolean).join("\n");
function langScript(code) {
  if (!langScripts.has(code)) {
    let stockDrills;
    if (code === "ru") {
      // The shipped target tasks are in the original site files, not training-set.json.
      let targets = [];
      try { targets = JSON.parse(fs.readFileSync(resolve(WORKSHOP_LIST)[1], "utf-8")).data || []; } catch {}
      stockDrills = Object.fromEntries([...targets, ...trainingSet.items].map(item => [item.shareCode, item.name]));
    }
    const pack = JSON.stringify({ code, strings: stringsFor(code), stockDrills, css: langCssRules() }).replace(/</g, "\\u003c");
    langScripts.set(code, Buffer.from(`window.__aimLangPack = ${pack};\n${LANG_RUNTIME}`, "utf-8"));
  }
  return langScripts.get(code);
}
// The bundled game uses the same round UI for stock and player-authored scenes. Keep the
// author's title there even if it happens to be an exact dictionary key, such as "Tracking".
const RUN_VIEW_FILE = "/next/js/Hwnlm6zD.js";
function markSceneTitles(source) {
  for (const [tag, props, title, brief] of [
    ["div", "Kl", "cf['value']['name']", "cf['value']"],
    ["h1", "null", "cf['value']['name']", "cf['value']"],
    ["h2", "null", "cA['value']", "cd['value']"],
  ]) {
    const attrs = `{...${props},'data-aim-no-translate':window.__aimLang?.sceneTitleAttr?.(${brief})}`;
    source = source.replace(`bz('${tag}',${props},bC(${title}),0x1)`,
      `bz('${tag}',${attrs},bC(${title}),0x9,['data-aim-no-translate'])`);
  }
  return source;
}
// Electron's insertCSS styles aren't exposed through document.styleSheets, so translate their
// literal pseudo-element labels before injecting the theme. Selectors and media rules stay intact.
let russianTheme;
function themeFor(code) {
  if (code !== "ru") return THEME_CSS;
  const strings = stringsFor(code);
  return russianTheme ??= THEME_CSS.replace(/(\bcontent:\s*)"([^"\\\r\n]+)"/g, (rule, prefix, label) => {
    const text = label.trim();
    return Object.hasOwn(strings, text) ? prefix + JSON.stringify(label.replace(text, () => strings[text])) : rule;
  });
}
const LANG_HEAD = `<script>(() => { let c = "en";
try { const saved = localStorage.getItem("aim-ui-lang"); if (${JSON.stringify(LANG_CODES)}.includes(saved)) c = saved; } catch {}
document.documentElement.lang = c === "zh" ? "zh-CN" : c;
if (c !== "en") document.write('<script src="${LANG_PACK}' + c + '.js"><\\/script>');
else window.__aimLang = { ready: true, code: "en", t: s => s, protect() {} }; })();</script>`;
// One executeJavaScript call avoids Electron registering a did-stop-loading
// listener for each UI script while the page is still loading.
const UI_SCRIPTS = [
  ["PAGE WATCH", PAGE_WATCH_JS],
  ["HAS CLASSES", HAS_CLASSES_JS],
  ["CONTENT API", CONTENT_API_JS],
  ["AUDIO MIX", AUDIO_MIX_JS],
  ["LANGUAGE", LANGUAGE_JS],
  ["SNIPER SCOPES", SNIPER_SCOPES_JS],
  ["FAN AUDIO", FAN_AUDIO_JS],
  ["ADVANCED TRACERS", ADVANCED_TRACERS_JS],
  ["LOCAL CUSTOMIZATION", LOCAL_CUSTOMIZATION_JS],
  ["HIT SOUND", HIT_SOUND_JS],
  ["ANGLE AIDS", ANGLE_AIDS_JS],
  ["PLAYER TOOLS", PLAYER_TOOLS_JS],
  ["INTERFACE MODE", INTERFACE_MODE_JS],
  ["EXIT BUTTON", EXIT_BUTTON_JS],
  // Normal gameplay skips recording; the diagnostic launcher sets AIM_FRAME_LOG=1.
  ...(FRAME_LOG_ENABLED ? [["FRAME LOG", FRAME_LOG_JS]] : []),
  ["FRAME METER", FRAME_METER_JS],
  // release-no-dev-tools-v1: the detailed recorder (Ctrl+Shift+P/R/C/L, automatic per-frame logs on disk) is a
  // test tool; installed builds leave it out.
  ...(app.isPackaged ? [] : [["DETAILED PERFORMANCE", "import('/local/performance-meter.mjs').catch(error => console.error('Performance meter:', error));"]]),
  ["VIDEO SETTINGS", VIDEO_SETTINGS_JS],
  ["VC UI", VC_UI_JS],
  ["LOBBY BAR", LOBBY_BAR_JS],
  ["AIMVAL CARD", AIMVAL_CARD_JS],
  ["COLLECTION", COLLECTION_JS],
  ["LEADERBOARDS", LEADERBOARDS_JS],
  ["TARGET WORKSHOP", TARGET_WORKSHOP_JS],
  ["ENEMY RANK CARDS", ENEMY_RANK_CARDS_JS],
  ["KEY LAYOUT", KEY_LAYOUT_JS],
  ["BUDDY COLLECTION", BUDDY_COLLECTION_JS],
  ["AIM RUSH BOTS", AIM_RUSH_BOTS_JS],
  ["MATCH LOBBY", MATCH_LOBBY_JS],
  ["NATIVE ROUND", NATIVE_ROUND_UI_JS],
  ["PLAYLIST", PLAYLIST_JS],
  ["AGENT PICKER", AGENT_PICKER_JS],
  ["SCOPE ZOOM SETTING", SCOPE_ZOOM_SETTING_JS],
  ["NATIVE VIDEO SETTING", NATIVE_VIDEO_SETTING_JS],
  ["AUTO EQUIP SETTING", AUTO_EQUIP_SETTING_JS],
  ["DISCORD STATUS SETTING", DISCORD_STATUS_SETTING_JS],
  ["SKIP DEATH SETTING", SKIP_DEATH_SETTING_JS],
  ["STUDIO LAUNCH", STUDIO_LAUNCH_JS],
  ["COMMUNITY WORKSHOP", COMMUNITY_WORKSHOP_JS],
  ["WORKSHOP LAYOUT", WORKSHOP_LAYOUT_JS],
  ["WORKSHOP 3D COVERS", WORKSHOP_3D_JS],
  ["SHOT GRAPH", SHOT_GRAPH_JS],
  ["MOVEMENT HUD", MOVEMENT_HUD_JS],
  ["RELEASE UPDATES", RELEASE_UPDATES_JS],
  ["VALORANT IMPORT", VALORANT_IMPORT_JS],
  ["BRAND NAME", BRAND_NAME_JS],
  ...VC_SCREENS.map((n) => [`VC ${n.toUpperCase()}`, fs.readFileSync(path.join(__dirname, `vc-ui/${n}.js`), "utf-8")]),
];
// The startup screen goes in on its own, straight away (see createWindow).
// Test copy: with the recorder on, each script runs under its own name so the slow-frame
// logs say which one a stall came from. Normal gameplay uses the plain form.
const uiScriptRun = (name, source) => {
  const body = !FRAME_LOG_ENABLED
    ? source
    : `(0, eval)(${JSON.stringify(`${source}\n//# sourceURL=aim-ui/${name.toLowerCase().replace(/ /g, "-")}.js`)});`;
  return `try {\n${body}\n} catch (err) { console.error(${JSON.stringify(name)} + ":", err); }`;
};
const STARTUP_SCREEN_RUN = uiScriptRun("STARTUP SCREEN", STARTUP_SCREEN_JS);
let UI_SCRIPT_BATCH, BROWSER_BODY;
// The lobby page opened in a normal browser (http://localhost:8137/aim) gets the same look and UI
// scripts as the game window, built into the page, so it shows the red openVaim UI instead of the
// site's own green one. The game window is left alone (it adds these itself, see createWindow);
// it is recognised by "Electron" in its user agent. Desktop-only features still need the game window.
const noCloseTag = (text, tag) => text.replace(new RegExp(`</${tag}`, "gi"), `<\\/${tag}`);
const BROWSER_HEAD = `<style id="aim-browser-theme">${noCloseTag([HIDE_CSS, UI_CSS, THEME_CSS, OFFLINE_CSS].join("\n"), "style")}</style>`;
// Collection runs in the lobby window. Only allow IDs already verified in the main process.
function registerSkinLibrary() {
  const loader = require("./custom-skins.js");
  const library = loader.library();
  function trusted(event) {
    return mainWindow && !mainWindow.isDestroyed() && event.sender === mainWindow.webContents &&
      event.senderFrame === event.sender.mainFrame && new URL(event.senderFrame.url).origin === ORIGIN;
  }
  ipcMain.handle("aim:skins:list", (event,retry) => {
    if (trusted(event)) return library.catalog(loader.current().list,retry === true);
  });
  ipcMain.handle("aim:skins:preview", (event,id) => {
    if (trusted(event)) return library.preview(id);
  });
  ipcMain.on("aim:skins:cancel", (event,id) => {
    if (trusted(event)) library.cancel(id);
  });
  // A skin was downloaded or deleted on demand (content-store.js): what Collection shows now.
  ipcMain.handle("aim:content:skins", event => {
    if (!trusted(event)) return;
    const fresh = loader.refresh();
    prepareLobbyScripts(fresh);
    return {list:fresh.list,more:fresh.more,levels:fresh.levels};
  });
  let pending = false;
  ipcMain.handle("aim:skins:change", async (event,action,id) => {
    if (!trusted(event) || !["download","delete"].includes(action) || typeof id !== "string") return;
    if (pending) return {error:"A skin change is already in progress."};
    pending = true;
    function beforeCommit() {
      if (!trusted(event) || nativeRoundApi?.inRound()) throw Error("Finish the current round first.");
    }
    try {
      beforeCommit();
      const list = loader.current().list;
      if (action === "delete") {
        const skin = list.find(s=>s.id === id);
        if (!skin || !library.managed(id)) return {error:"Only downloaded skins can be deleted."};
        // skin-delete-inline-v1 (18 Dec 2026): Collection confirms with a second click on the button.
      }
      const progress = (id,done,total)=>{
        if (trusted(event)) event.sender.send("aim:skins:progress",{id,done,total});
      };
      await library.change(action,id,{count:list.length,progress,beforeCommit});
      const fresh = loader.refresh();
      prepareLobbyScripts(fresh);
      nativeRoundApi?.skinsChanged();
      return {list:fresh.list};
    } catch (error) {
      if (error.name === "AbortError") return {cancelled:true};
      console.warn("Collection skin change:",error.message);
      return {error:error.code === "ENOSPC" ? "Not enough disk space." :
        // skin-busy-v1: DOMException timeouts carry a numeric code, so they used to read as "busy".
        error.name === "TimeoutError" ? "The download took too long. Check your connection and try again." :
        error.message === "fetch failed" || error.message === "terminated" ? "The connection to GitHub was lost. Try again." :
        ["EPERM","EBUSY","EACCES"].includes(error.code) ? "Another program is using the skin files (often antivirus). Wait a moment and try again." :
        error.code ? "Skin files are unavailable (" + error.code + "). Try again." : error.message};
    } finally { pending = false; }
  });
}

function prepareLobbyScripts(catalog) {
  customSkinCatalog = catalog;
  const skins = ["NATIVE SKIN CATALOG", "window.__aimFolderSkins = " + JSON.stringify(catalog.list) + ";\nwindow.__aimMoreSkins = " + JSON.stringify(catalog.more || []) + ";\nwindow.__aimSkinLevels = " + JSON.stringify(catalog.levels || []) +
    ";\nwindow.__aimSkinStateParts = " + (catalog.stateParts === true) + ";"];
  UI_SCRIPT_BATCH = [skins, ...UI_SCRIPTS].map(([name, source]) => uiScriptRun(name, source)).join("\n");
  BROWSER_BODY = `<script>${noCloseTag(STARTUP_SCREEN_RUN, "script")}</script><script>${noCloseTag(UI_SCRIPT_BATCH, "script")}</script>`;
}
function themedForBrowser(html) {
  let out = html.replace(/<\/head>/i, (m) => BROWSER_HEAD + m); // function: no $ patterns
  out = /<\/body>/i.test(out) ? out.replace(/<\/body>(?![\s\S]*<\/body>)/i, (m) => BROWSER_BODY + m) : out + BROWSER_BODY;
  return out;
}
const SHOT_LOOP_FILE = "/next/js/OkAdunfX.js";
const SHOT_LOOP_FROM = 'xe.kind==="shot"&&(Kt.push(xe.tick*ve)';
const SHOT_LOOP_TO = 'xe.kind==="shot"&&(window.__aimShot?.(xe),Kt.push(xe.tick*ve)';

// The runtime translator (dictionary wrapper) was retired in batch 111 (6 Nov 2026): every served screen is direct
// English in code and data; see previews/direct-english/batch-111-translator-retire/README.md.
// aimval-card-v1: the lobby card's clip list and clips, the only internet addresses a page may load.
const AIMVAL_CLIPS = /^https:\/\/bambooz\.dev\/aimval\/clips(\.json|\/[a-f0-9]{64}\.mp4)$/;
const ALWAYS_ALLOWED = new Set(["devtools:", "data:", "blob:", "about:", "chrome-extension:", "chrome:"]);

// Extra scenarios (training-set.json, built by tools/make_training_set.py) are added to
// the official training list and their scene files are served like the official ones,
// so they show up in the lobby with results and training history.
const WORKSHOP_LIST = "/prod-api/api/v1/public/val/aimlab/workshop";
const SCENE_PREFIX = "/prod-api/api/v1/public/val/aimlab/scenes/";
const COMMUNITY_ITEMS = "/prod-api/api/v1/public/val/aimlab/pw/items";
// The local workshop service runs separately during development. A deployed
// endpoint can be supplied with AIM_WORKSHOP_API; failure always falls back to
// the library bundled with this test copy.
// workshop-online-default-v1: installed and source copies both use the public service.
// For a local workshop service set AIM_WORKSHOP_API=http://127.0.0.1:8138 before npm start.
const WORKSHOP_API_ONLINE = "https://aimtrainer-workshop.aimtw-hub.workers.dev";
const WORKSHOP_API_BASE = (process.env.AIM_WORKSHOP_API || WORKSHOP_API_ONLINE).replace(/\/$/, "");
const WORKSHOP_READ_TIMEOUT = /^http:\/\/(?:127\.0\.0\.1|localhost)(?::|\/|$)/i.test(WORKSHOP_API_BASE) ? 650 : 5000;
const DISCORD_CLIENT_ID = "1569347030931738865";
// Discord returns to this game's own local server, whichever port it runs on (8000 in
// the release, 8137 in the test copy). Both are registered with the service and Discord.
const WORKSHOP_REDIRECT = `http://127.0.0.1:${PORT}/api/local/workshop/oauth/callback`;
// An upload the moderator is trying out before deciding: listed in VALORANT Training and
// served like a drill of their own until it is decided or the game closes.
let reviewPreview = null;
const WORKSHOP_SESSION_FILE = path.join(app.getPath("userData"), "workshop-session.json");
let oauthPending = null;
// A session is only ever sent to the service that issued it: switching between the
// local and online launchers must not hand one service's token to the other.
function savedWorkshopSession() {
  try {
    const saved = JSON.parse(fs.readFileSync(WORKSHOP_SESSION_FILE, "utf8"));
    return saved && saved.api === WORKSHOP_API_BASE && typeof saved.token === "string" ? saved : null;
  } catch { return null; }
}
function forgetWorkshopSession() {
  try { fs.unlinkSync(WORKSHOP_SESSION_FILE); }
  catch (error) { if (error.code !== "ENOENT") throw error; }
}
// Errors carry .offline (service not reached) or .status (service answered with an error),
// and always a message that can be shown to the player as is.
async function workshopRequest(route, { method = "GET", body, authorized = false } = {}) {
  const saved = authorized ? savedWorkshopSession() : null;
  if (authorized && !saved?.token) throw new Error("Sign in with Discord first.");
  let response;
  try {
    response = await fetch(WORKSHOP_API_BASE + route, {
      method, signal: AbortSignal.timeout(12000),
      headers: { ...(body ? { "content-type": "application/json" } : {}),
        ...(saved ? { authorization: "Bearer " + saved.token } : {}) },
      ...(body ? { body: JSON.stringify(body) } : {}),
    });
  } catch (error) {
    const failure = new Error(error?.name === "TimeoutError"
      ? "The workshop service took too long to answer. Try again."
      : "Could not reach the workshop service. Check your connection.");
    failure.offline = true;
    throw failure;
  }
  // An outage page from the host is HTML, not JSON.
  let result = null;
  try { result = await response.json(); } catch {}
  if (!response.ok || !result || typeof result !== "object") {
    const failure = new Error(typeof result?.error === "string" && result.error
      ? result.error : "The workshop service is unavailable. Try again later.");
    failure.status = response.status;
    throw failure;
  }
  return result;
}
function notifyWorkshopAuth(message) {
  if (mainWindow && !mainWindow.isDestroyed()) mainWindow.webContents.send("aim:workshop:auth", message);
}

// The page Discord sign-in returns to in the player's browser: a small dark card in the game's
// style (fixed wording only, nothing from the request is shown). Removes the one-time code from
// the address bar once it has been used.
function signInPage(ok, title, text) {
  const esc = (value) => String(value).replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);
  return `<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>openVaim sign-in</title><style>
html,body{height:100%;margin:0}body{display:grid;place-items:center;background:#0b0d12;color:#d6d9df;font:15px/1.5 "Bahnschrift","Segoe UI",system-ui,sans-serif}
.card{width:min(400px,calc(100% - 40px));box-sizing:border-box;padding:30px 32px 28px;text-align:center;background:#12151c;border:1px solid #262b36;border-top:3px solid ${ok ? "#ff4655" : "#9aa1ae"};border-radius:10px;box-shadow:0 18px 50px #0008}
.mark{display:inline-grid;place-items:center;width:42px;height:42px;margin-bottom:14px;border-radius:50%;background:${ok ? "#ff465522" : "#9aa1ae22"};color:${ok ? "#ff4655" : "#c2c7d0"};font-size:22px;font-weight:800}
h1{margin:0 0 6px;font-size:22px;font-weight:800;color:${ok ? "#ff5a67" : "#ffffff"}}p{margin:0;color:#a7adb9}
.brand{margin-top:18px;font-size:11px;font-weight:700;letter-spacing:.18em;color:#5d6472}
</style><div class="card"><div class="mark">${ok ? "&#10003;" : "!"}</div><h1>${esc(title)}</h1><p>${esc(text)}</p><div class="brand">OPENVAIM</div></div>
<script>history.replaceState(null,"",location.pathname)</script></html>`;
}
async function finishWorkshopLogin(url, res) {
  const pending = oauthPending;
  // Only the request carrying this sign-in's own state may use it up. Anything else that
  // reaches this address (another web page, a stale tab) is answered without touching the
  // sign-in in progress and without a message in the game.
  const given = Buffer.from(String(url.searchParams.get("state") || ""));
  const expected = Buffer.from(pending ? pending.state : "");
  const matches = !!pending && given.length === expected.length && crypto.timingSafeEqual(given, expected);
  if (matches) oauthPending = null; // an authorization code can be submitted only once
  const fail = (message) => {
    if (matches) notifyWorkshopAuth({ ok: false, message });
    res.writeHead(400, { "content-type": "text/html; charset=utf-8", "cache-control": "no-store" });
    const safe = message.includes("cancelled")
      ? "Sign-in was cancelled. You can close this tab."
      : message.includes("outdated") || message.includes("Not found")
      ? "The workshop service is outdated. Restart it, then try Publish again."
      : message.includes("Discord rejected")
      ? "Discord rejected the sign-in code. Start a new sign-in from openVaim."
      : message.includes("expired") || message.includes("security check")
      ? "This sign-in expired or failed the security check. Start again from openVaim."
      : "The workshop service could not finish sign-in. Check the connection, then try again.";
    res.end(signInPage(false, "Sign-in didn't finish", safe));
  };
  if (!matches || Date.now() - pending.started > 300000) {
    return fail("Discord sign-in expired or the security check failed.");
  }
  if (!url.searchParams.get("code")) {
    return fail(url.searchParams.get("error") ? "Discord sign-in was cancelled." : "Discord sign-in expired or the security check failed.");
  }
  try {
    const result = await workshopRequest("/v1/auth/discord/exchange", { method: "POST",
      body: { code: url.searchParams.get("code"), verifier: pending.verifier, redirectUri: WORKSHOP_REDIRECT } });
    const temp = WORKSHOP_SESSION_FILE + ".tmp";
    fs.mkdirSync(path.dirname(WORKSHOP_SESSION_FILE), { recursive: true });
    fs.writeFileSync(temp, JSON.stringify({ api: WORKSHOP_API_BASE, token: result.token, user: result.user }));
    fs.renameSync(temp, WORKSHOP_SESSION_FILE);
    notifyWorkshopAuth({ ok: true, user: result.user });
    res.writeHead(200, { "content-type": "text/html; charset=utf-8", "cache-control": "no-store" });
    res.end(signInPage(true, "Signed in!", "You can close this tab and return to openVaim."));
  } catch (error) { fail(error.message); }
}
async function workshopRead(route) {
  try {
    const response = await fetch(WORKSHOP_API_BASE + route, { signal: AbortSignal.timeout(WORKSHOP_READ_TIMEOUT) });
    if (!response.ok || Number(response.headers.get("content-length") || 0) > 2_000_000) return null;
    const value = await response.json();
    return value && value.code === "00000" ? value.data : null;
  } catch {
    return null;
  }
}
// The lobby asks for the catalog several times while it opens (home, list, batch). One
// answer, good or failed, is shared for a short while, so an unreachable service costs one
// timeout instead of one per request.
// list-size-v1 (2 Dec 2026): 20 s -> 5 min. The catalog read was ~3 of every 4 requests to the service (Cloudflare
// logs, 94k/day against a 100k free limit). Refresh, publishing, likes and mod actions still clear it at once.
const COMMUNITY_CACHE_MS = 300000;
let communityCache = { at: 0, promise: null };
const communityItems = new Map(); // workshop-download-v1: catalog entries as the service sent them
const communitySceneCache = new Map();
function approvedCommunityCards() {
  if (communityCache.promise && Date.now() - communityCache.at < COMMUNITY_CACHE_MS) return communityCache.promise;
  const promise = loadCommunityCards().catch((error) => {
    console.log(`COMMUNITY WORKSHOP: ${error && error.message}`);
    return [];
  });
  const entry = { at: Date.now(), promise };
  communityCache = entry;
  // An empty answer (service slow or unreachable) is kept only 20 s, as before, so the list comes back soon.
  promise.then((cards) => { if (!cards.length && communityCache === entry) entry.at = Date.now() - COMMUNITY_CACHE_MS + 20000; });
  return promise;
}
async function loadCommunityCards() {
  const items = [];
  // list-size-v1 (2 Dec 2026): one request for up to 500 drills (the service then had 108, which cost 2 requests per
  // read in pages of 100). An older service ignores size and answers 100 per page: a page of exactly 100 asks the next.
  for (let page = 1; page <= 50; page++) {
    const batch = await workshopRead("/v1/workshop?page=" + page + "&size=500");
    if (!Array.isArray(batch)) break;
    items.push(...batch);
    if (batch.length !== 100 && batch.length !== 500) break;
  }
  // Bundled training scenarios are seeded in the local service for testing,
  // but they are not community uploads and have their own scene source.
  const uploads = items.filter((item) => !trainingSet.scenes[item.shareCode]);
  for (const item of uploads) {
    communityItems.set(item.shareCode, item); // workshop-download-v1
    // description-v1: a downloaded drill takes the creator's newer name and description
    const kept = downloads().get(item.shareCode);
    if (kept && (kept.item.name !== item.name || (kept.item.description || "") !== (item.description || ""))) {
      kept.item = { ...kept.item, name: item.name, description: item.description || "" };
      try { fs.writeFileSync(path.join(DOWNLOAD_DIR(), item.shareCode + ".json"), JSON.stringify({ item: kept.item, scene: kept.scene, at: kept.at })); } catch {}
    }
  }
  // download-refresh-v1 (19 Dec 2026, user): a downloaded drill is played instead of the online one, so after its creator
  // (or a moderator) updates it, the player kept the old version (Thom's ranked drills: no walls, no agent lock). A newer
  // published version replaces the downloaded copy.
  await Promise.all(uploads.map(async (item) => {
    const kept = downloads().get(item.shareCode);
    if (!kept || !item.updateTime || String(kept.scene?.updateTime || "") === String(item.updateTime)) return;
    const scene = await workshopRead("/v1/scenes/" + item.shareCode);
    if (!scene || String(scene.updateTime) !== String(item.updateTime)) return;
    kept.scene = scene;
    communitySceneCache.set(item.shareCode, scene); // score-gate-v2 compares with this one
    kept.item = { ...kept.item, name: item.name, description: item.description || "", updateTime: item.updateTime };
    try { fs.writeFileSync(path.join(DOWNLOAD_DIR(), item.shareCode + ".json"), JSON.stringify({ item: kept.item, scene: kept.scene, at: kept.at })); } catch {}
  }));
  // workshop-idle-v1: a published drill's scene never changes, so it is read once per session (every refresh used to
  // re-read the scene of each drill without a summary: one D1 read per drill every 20 s).
  const entries = await Promise.all(uploads.map(async (item) => {
    if (item.facts) return { item, scene: null };
    if (!communitySceneCache.has(item.shareCode)) {
      const scene = await workshopRead("/v1/scenes/" + item.shareCode);
      if (scene) communitySceneCache.set(item.shareCode, scene);
      return { item, scene };
    }
    return { item, scene: communitySceneCache.get(item.shareCode) };
  }));
  return communityFeed.catalog(entries);
}
let trainingSet = { items: [], scenes: {} };
// drill-rename-v1: lobby rename only where the scenario sources are (this unpacked copy, never a packed release).
const RENAME_DIR = !app.isPackaged && fs.existsSync(path.join(__dirname, "..", "scenarios")) ? path.join(__dirname, "..", "scenarios") : null;
try {
  trainingSet = JSON.parse(fs.readFileSync(path.join(__dirname, "training-set.json"), "utf-8"));
} catch {}

// creator-lobby-split-v1 (user, 14 Nov 2026): Creator edits no longer change the VALORANT Training drills (the
// studio-autoexport-v1 save hook is gone). To bring Creator changes over on purpose:
// node tools/export-studio-drills.mjs (ONLY=<Creator codes>) then node scripts/build-scenarios.mjs.
// Lobby edits in this unpacked copy (rank pick, rename) are written into scenarios/ and rebuilt one after another.
const lobbyCodeOf = (code) => crypto.createHash("sha256").update(`creator-to-lobby:${code}`).digest("hex").slice(0, 16);
let creatorExports = Promise.resolve();
// drill-names-v1: a player's own names for VALORANT Training drills (lobby card rename in a released game).
const DRILL_NAMES_FILE = () => path.join(app.getPath("userData"), "drill-names.json");
let drillNames = {};
try { drillNames = JSON.parse(fs.readFileSync(DRILL_NAMES_FILE(), "utf-8")) || {}; } catch {}
const drillName = (item) => (item && drillNames[item.shareCode]) || (item && item.name) || "";
function runNodeTool(args, env) {
  return new Promise((resolve, reject) => {
    const child = require("child_process").spawn("node", args, { cwd: path.join(__dirname, ".."), env: { ...process.env, ...env }, windowsHide: true });
    let out = "", err = "";
    child.stdout.on("data", (d) => { out += d; });
    child.stderr.on("data", (d) => { err += d; });
    child.on("error", reject);
    child.on("close", (code) => (code === 0 ? resolve(out) : reject(new Error((err || out).trim().slice(-600)))));
  });
}
async function rebuildTrainingSet() {
  await runNodeTool(["scripts/build-scenarios.mjs"]);
  trainingSet = JSON.parse(fs.readFileSync(path.join(__dirname, "training-set.json"), "utf-8"));
}
// The scenarios/ file of a VALORANT Training drill: { file, text, data } or null.
function scenarioFile(code) {
  if (!RENAME_DIR) return null;
  for (const f of fs.readdirSync(RENAME_DIR).filter((f) => f.endsWith(".json"))) {
    const text = fs.readFileSync(path.join(RENAME_DIR, f), "utf-8").replace(/^﻿/, "");
    if (!text.includes(code)) continue;
    try { const data = JSON.parse(text); if (data && data.item && data.item.shareCode === code) return { file: f, text, data }; } catch {}
  }
  return null;
}
// rank-default-v1: in this unpacked copy a rank picked on a VALORANT Training card is written into the drill, so it
// is that drill's rank for every player after a release (not just a pick on this PC). A drill exported from the
// Creator gets it in its Creator drill (every bot's "Shoots back") and is exported again; any other drill gets the
// rank's shooting written into its scenarios/ file. Records: the scene changes, so it starts a new record line.
async function setDefaultRank(code, rank) {
  const hit = scenarioFile(code);
  if (!hit || !hit.data.scene || hit.data.scene.doc === undefined) throw new Error("Scenario file not found.");
  const sc = hit.data.scene, asText = typeof sc.doc === "string";
  const next = enemyRank.applyRank(asText ? JSON.parse(sc.doc) : sc.doc, rank);
  sc.doc = asText ? JSON.stringify(next) : next;
  const indent = (/\n( +|\t)"/.exec(hit.text) || [, ""])[1];
  fs.writeFileSync(path.join(RENAME_DIR, hit.file), JSON.stringify(hit.data, null, indent) + (hit.text.endsWith("\n") ? "\n" : ""));
  await rebuildTrainingSet();
}

const REMOVED_SCRIPTS = new Set([
  "/_assets/r20261021-1/js/account.js",
  "/_assets/r20261021-1/js/performance-access.js",
  "/_assets/r20261021-1/js/performance-diagnostics-ui.mjs",
  "/_assets/r20261021-1/js/diagnostic-delivery.mjs",
]);

// Stylesheets of removed parts (the account / payment panels), served empty.
const REMOVED_STYLES = new Set([
  "/_assets/r20261021-1/css/account.css",
]);

// enemy-rank-v1: the enemy rank picked on each lobby drill card (enemy-rank.js), { shareCode: rank }.
const enemyRank = require("./enemy-rank.js");
// creator-to-lobby-v1: lobby drills made from Creator drills get new agents, guns and crouching on every start.
const drillShuffle = require("./drill-shuffle.js");
const ENEMY_RANK_FILE = path.join(app.getPath("userData"), "enemy-ranks.json");
let enemyRanks = {};
try { enemyRanks = JSON.parse(fs.readFileSync(ENEMY_RANK_FILE, "utf-8")) || {}; } catch {}
function saveEnemyRanks() {
  try { fs.writeFileSync(ENEMY_RANK_FILE, JSON.stringify(enemyRanks)); } catch (err) { console.log(`ENEMY RANK: ${err}`); }
}

// aim-rush-bots-v1: bot count picked on the Aim Rush cards (aim-rush-room.js), { shareCode: { bots } }.
const aimRushRoom = require("./aim-rush-room.js");
const drillTweaks = require("./drill-tweaks.js"); // drill-tweaks-v1: round length + headshots only, per drill
// score-gate-v1 (16 Dec 2026, user: changed drills must never reach the Workshop leaderboard): what was changed in
// a drill when the game last asked for it (enemy rank, round length, headshots only, tracking speed/distance/movement,
// AIR TRACKING bots). The same scene address serves the Workshop page and My scenarios / playlists, so a pick made in
// the lobby also changes a round started from the Workshop page. aim:workshop:submitScore refuses those rounds.
const servedChanges = new Map(); // code -> [reason, ...]
// score-gate-v2 (16 Dec 2026): a downloaded drill is served from its file in workshop-downloads/ - also to rounds
// started on the Workshop page - and that file can be edited. code -> the scene served from it; a score is only
// sent when it still matches the published drill (published scenes never change).
const servedCopies = new Map();
const stableJson = (value) => JSON.stringify(value, (_key, v) => v && typeof v === "object" && !Array.isArray(v)
  ? Object.fromEntries(Object.keys(v).sort().map((k) => [k, v[k]])) : v);
// drill-locks-v1 (16 Dec 2026): the agent a served drill locks (rules.lockAgent), code -> agent id.
const servedLocks = new Map();
const servedShuffles = new Map();
function lockOf(scene) {
  try { const doc = typeof scene?.doc === "string" ? JSON.parse(scene.doc) : scene?.doc; return typeof doc?.rules?.lockAgent === "string" ? doc.rules.lockAgent : null; } catch { return null; }
}
function drillChanges(code, scene) {
  const out = [];
  const info = scene ? enemyRank.info(scene, enemyRanks[code]) : null;
  if (enemyRanks[code] && (!info || !info.eligible || info.rank !== info.made)) out.push("enemy rank was changed");
  const t = drillTweaks.clean(drillTweakPicks[code]);
  if (t.seconds) out.push("round length was changed");
  if (t.heads) out.push("headshots only is on");
  if (t.trBots || t.trSpeed || t.trDist || t.trMove) out.push("tracking settings were changed");
  return out;
}
const DRILL_TWEAKS_FILE = path.join(app.getPath("userData"), "drill-tweaks.json");
let drillTweakPicks = {};
try { drillTweakPicks = JSON.parse(fs.readFileSync(DRILL_TWEAKS_FILE, "utf-8")) || {}; } catch {}
const AIM_RUSH_ROOM_FILE = path.join(app.getPath("userData"), "aim-rush-room.json");
let aimRushPicks = {};
try { aimRushPicks = JSON.parse(fs.readFileSync(AIM_RUSH_ROOM_FILE, "utf-8")) || {}; } catch {}

function sendJson(req, res, value) {
  const body = Buffer.from(JSON.stringify(value), "utf-8");
  res.writeHead(200, { "Content-Type": "application/json", "Content-Length": body.length, "Cache-Control": "no-cache" });
  res.end(req.method === "HEAD" ? undefined : body);
}

// Single instance only: a second launch just focuses the first window.
if (!app.requestSingleInstanceLock()) {
  app.quit();
  process.exit(0);
}

if (app.isPackaged && process.platform === "win32" && !process.env.PORTABLE_EXECUTABLE_FILE &&
    !fs.existsSync(path.join(process.resourcesPath, "local-build"))) {
  try {
    const { recoverInterruptedPatch } = require("./patch-apply.cjs");
    if (!recoverInterruptedPatch(path.dirname(app.getPath("exe")), app.getPath("userData"))) process.exit(0);
  } catch (error) {
    dialog.showErrorBox("openVaim", `Could not recover the interrupted update. Run the full installer to repair the game.\n\n${error.message}`);
    process.exit(1);
  }
}

// Desktop shell settings saved on this PC (Discord status). video-rows-v1 (15 Dec 2026): the VSync (desktop) row is
// gone (it only changed how the menus are drawn, never native rounds); VSync is always off, old saves are ignored.
const SHELL_FILE = path.join(app.getPath("userData"), "shell-settings.json");
let shellSettings = {};
try {
  shellSettings = { ...shellSettings, ...JSON.parse(fs.readFileSync(SHELL_FILE, "utf-8")) };
} catch {}
const VSYNC = false;
// discord-status-v1 (discord-status.js): Discord status with Join/Download buttons; on unless the player turned it off.
const discordStatus = require("./discord-status");
const discordStatusOn = () => shellSettings.discordStatus !== false;
ipcMain.on("aim:discord:get", (event) => { event.returnValue = discordStatusOn(); });
ipcMain.on("aim:discord:set", (_event, on) => {
  shellSettings.discordStatus = on === true;
  try { fs.writeFileSync(SHELL_FILE, JSON.stringify(shellSettings, null, 2)); } catch (err) { console.log(`SHELL SETTINGS: ${err}`); }
  discordStatus.setEnabled(discordStatusOn());
});

// display-mode-v1 (15 Dec 2026): Settings > Video > Display mode. 0 Fullscreen, 1 Windowed fullscreen, 2 Windowed.
// The menu window is fullscreen for 0/1 and a normal maximized window for 2; native rounds read the same choice
// from aim-native-video-v1 "display" (exclusive fullscreen for 0, the menu window's area for 2).
const displayMode = () => [0, 1, 2].includes(shellSettings.displayMode) ? shellSettings.displayMode : 1;
function applyDisplayMode(win) {
  if (!win || win.isDestroyed()) return;
  if (displayMode() === 2) {
    if (win.isFullScreen()) win.setFullScreen(false);
    if (!win.isMaximized()) win.maximize();
  } else if (!win.isFullScreen()) {
    win.setFullScreen(true);
  }
}
ipcMain.on("aim:display:get", (event) => { event.returnValue = displayMode(); });
ipcMain.on("aim:display:set", (event, mode) => {
  if (![0, 1, 2].includes(mode) || mode === displayMode()) return;
  shellSettings.displayMode = mode;
  try { fs.writeFileSync(SHELL_FILE, JSON.stringify(shellSettings, null, 2)); } catch (err) { console.log(`SHELL SETTINGS: ${err}`); }
  applyDisplayMode(BrowserWindow.fromWebContents(event.sender));
});

// Performance: no vsync, discrete GPU, no throttling. Measured on a 240 Hz
// display: vsync off renders at the full refresh rate (240 FPS), while adding
// "disable-frame-rate-limit" drops this Chromium back to a fixed 60 FPS.
// Above the refresh rate, the game's own "Unlimited" frame mode takes over.
if (!VSYNC) app.commandLine.appendSwitch("disable-gpu-vsync");
app.commandLine.appendSwitch("force_high_performance_gpu");
// coach-switch-v1: the AI coach, off and not downloaded until the player switches it on (coach-link.js).
const coachLink = require("./coach-link").setup({ app, ipcMain, dialog, BrowserWindow, web: [MODS, OUT], getWindow: () => mainWindow && !mainWindow.isDestroyed() ? mainWindow : null,
  trusted: (event) => { try { return event.sender === mainWindow?.webContents && event.senderFrame === event.sender.mainFrame && new URL(event.senderFrame.url).origin === ORIGIN; } catch { return false; } } });
app.commandLine.appendSwitch("disable-renderer-backgrounding");
app.commandLine.appendSwitch("disable-background-timer-throttling");
app.commandLine.appendSwitch("disable-backgrounding-occluded-windows");
// Compiled GPU shaders are kept on disk between launches; Chromium's default
// (~6 MB) is too small for all maps, so shaders were evicted and recompiled,
// freezing the first round of a map for 0.3-0.4 s.
app.commandLine.appendSwitch("gpu-disk-cache-size-kb", String(256 * 1024));
app.commandLine.appendSwitch("gpu-program-cache-size-kb", String(128 * 1024));
// Keep the UI animations even when Windows "Animation effects" is off: the game hides
// its end-of-round verdict splash with an animation, and the theme's motion needs it.
app.commandLine.appendSwitch("force-prefers-no-reduced-motion");

let meta = {};
let mainWindow = null;

// path-guard-v1 (14 Nov 2026): Windows also splits paths on "\" and accepts "C:" drive parts, so a
// request like "/%5C..%5C..%5CWindows%5Cwin.ini" used to reach any file on the PC. Split on both
// separators, drop drive-like parts, and refuse any result that is not inside the site folder.
// safeJoin returns a path inside root, or null. Used by every route that maps a URL to a file.
function safeJoin(root, urlPath, fallback = "index.html") {
  const base = path.resolve(root);
  let p = String(urlPath);
  if (p.includes("\0")) return null;
  if (p.endsWith("/") || p.endsWith("\\")) p += fallback;
  const parts = p.split(/[\\/]+/).filter((x) => x !== "" && x !== "." && x !== ".." && !x.includes(":"));
  if (!parts.length && !fallback) return null;
  const full = path.resolve(base, ...(parts.length ? parts : [fallback]));
  return full.startsWith(base + path.sep) ? full : null;
}
const MISSING_FILE = path.join(OUT, "\0missing"); // isFile() is false for it, so the request gets a 404
function diskPath(urlPath) {
  const local = safeJoin(OUT, decode(urlPath));
  const thumbnail = customSkinCatalog.thumbnail(urlPath);
  // skin-tiles-v1: a picture made on this PC for a download's tile (framed like the rest) wins over its thumbnail
  if (thumbnail) return local && isFile(local) ? local : thumbnail;
  return local || MISSING_FILE;
}

function decode(s) {
  try {
    return decodeURIComponent(s);
  } catch {
    return s;
  }
}

function isFile(p) {
  try {
    return fs.statSync(p).isFile();
  } catch {
    return false;
  }
}

function isDir(p) {
  try {
    return fs.statSync(p).isDirectory();
  } catch {
    return false;
  }
}

function resolve(reqUrl) {
  const urlPath = decode(new URL(reqUrl, ORIGIN).pathname);
  const p = diskPath(urlPath);
  if (isDir(p)) {
    for (const name of [SELF_NAME, "index.html"]) {
      if (isFile(path.join(p, name))) return [urlPath, path.join(p, name)];
    }
    return [urlPath, null];
  }
  return [urlPath, isFile(p) ? p : null];
}

// pw-favorites-lookup-v1: Favorites > Community Workshop asks for the saved drills with one POST of their
// codes. Every other POST is an online feature that doesn't exist offline (404 below); this one is
// answered from the approved community drills, like the /batch/ address of COMMUNITY_ITEMS.
const COMMUNITY_LOOKUP = "/prod-api/api/v1/val/aimlab/pw/items/lookup";
function readJsonBody(req, limit = 64 * 1024) {
  return new Promise((resolveBody) => {
    let size = 0;
    const chunks = [];
    req.on("data", (chunk) => {
      size += chunk.length;
      if (size > limit) { req.destroy(); resolveBody(null); return; }
      chunks.push(chunk);
    });
    req.on("end", () => { try { resolveBody(JSON.parse(Buffer.concat(chunks).toString("utf-8"))); } catch { resolveBody(null); } });
    req.on("error", () => resolveBody(null));
  });
}

// iso-record-v1 (29 Nov 2026): the "ISO ULT — Play as Iso" card records every duel you play (app/site/local/
// iso-run-recorder.mjs) and saves it here, one JSON per run, in <userData>/iso-ult-runs/<day>/. Packed into the
// Kill Contract card's Iso bot by tools/iso-ult/pack-runs.mjs.
const ISO_RUN_POST = "/api/local/iso-ult-run";
const VM_POSE_POST = "/api/local/vm-pose"; // vm-pose-recorder-v1: Ctrl+Shift+P pose dumps -> test-data/vm-pose
const RAZE_RUN_POST = "/api/local/raze-run";
const RAZE_RUN_DIR = () => path.join(app.getPath("userData"), "raze-runs");
// raze-kit-v1: one JSON per recorded Raze run (app/site/local/raze-kit.mjs stepRazeRecord), for the Raze bot.
function razeRunValid(b) {
  if (!b || b.v !== 1 || b.hz !== 64 || b.row !== 7 || !Array.isArray(b.f) || b.f.length < 14 || b.f.length > 7 * 64 * 31 || b.f.length % 7) return false;
  if (!/^[LR][1-4]$/.test(b.wall) || !Number.isFinite(b.seconds) || !Array.isArray(b.events) || b.events.length > 40) return false;
  return b.f.every((x) => typeof x === "number" && Number.isFinite(x) && Math.abs(x) < 1000);
}
const ISO_RUN_DIR = () => path.join(app.getPath("userData"), "iso-ult-runs");
function isoRunValid(b) {
  if (!b || b.v !== 1 || b.hz !== 30 || !Array.isArray(b.f) || b.f.length < 12 || b.f.length > 6 * 30 * 15 || b.f.length % 6) return false;
  if (!["win", "loss", "timeout"].includes(b.result) || !Number.isFinite(b.at) || !Number.isFinite(b.dropAt)) return false;
  return b.f.every((x) => typeof x === "number" && Number.isFinite(x) && Math.abs(x) < 100);
}
function isoRunCount() {
  let n = 0;
  try { for (const day of fs.readdirSync(ISO_RUN_DIR())) try { n += fs.readdirSync(path.join(ISO_RUN_DIR(), day)).filter((f) => f.endsWith(".json")).length; } catch {} } catch {}
  return n;
}

async function handle(req, res) {
  const lookupPost = req.method === "POST" && decode(new URL(req.url, ORIGIN).pathname) === COMMUNITY_LOOKUP;
  const isoRunPost = !app.isPackaged && req.method === "POST" && decode(new URL(req.url, ORIGIN).pathname) === ISO_RUN_POST;
  const razeRunPost = !app.isPackaged && req.method === "POST" && decode(new URL(req.url, ORIGIN).pathname) === RAZE_RUN_POST;
  const vmPosePost = !app.isPackaged && req.method === "POST" && decode(new URL(req.url, ORIGIN).pathname) === VM_POSE_POST;
  if (req.method !== "GET" && req.method !== "HEAD" && !lookupPost && !isoRunPost && !razeRunPost && !vmPosePost) {
    // Online features (scores, accounts) don't exist offline.
    res.writeHead(404).end();
    return;
  }
  // Only this machine's own addresses. A web page that points another host name at
  // 127.0.0.1 (DNS rebinding) could otherwise read the player's drills through this server.
  const host = String(req.headers.host || "").toLowerCase();
  if (host !== `localhost:${PORT}` && host !== `${HOST}:${PORT}`) {
    res.writeHead(403).end();
    return;
  }
  const url = new URL(req.url, ORIGIN);
  const requested = decode(url.pathname);
  if (razeRunPost) {
    if (req.headers["x-aim-local"] !== "1") { res.writeHead(400).end(); return; }
    const body = await readJsonBody(req, 512 * 1024);
    if (!razeRunValid(body)) { res.writeHead(400).end(); return; }
    const now = new Date(), dir = path.join(RAZE_RUN_DIR(), now.toISOString().slice(0, 10)), name = `${now.toISOString().replace(/[:.]/g, "-")}-${body.wall}.json`;
    try {
      fs.mkdirSync(dir, { recursive: true });
      fs.writeFileSync(path.join(dir, name), JSON.stringify({ v: 1, hz: 64, row: 7, wall: body.wall, seconds: body.seconds, damage: Number(body.damage) || 0, saved: now.toISOString(), f: body.f, events: body.events }));
      let count = 0;
      for (const day of fs.readdirSync(RAZE_RUN_DIR())) try { count += fs.readdirSync(path.join(RAZE_RUN_DIR(), day)).filter((f) => f.endsWith(".json")).length; } catch {}
      sendJson(req, res, { saved: name, count });
    } catch (err) { console.log(`RAZE RUN: ${err}`); res.writeHead(500).end(); }
    return;
  }
  if (vmPosePost) {
    if (req.headers["x-aim-local"] !== "1") { res.writeHead(400).end(); return; }
    const body = await readJsonBody(req, 2 * 1024 * 1024);
    if (!body || body.marker !== "vm-pose-recorder-v1") { res.writeHead(400).end(); return; }
    const dir = path.join(TEST_ROOT, "test-data", "vm-pose"), name = new Date().toISOString().replace(/[:.]/g, "-") + ".json";
    try { fs.mkdirSync(dir, { recursive: true }); fs.writeFileSync(path.join(dir, name), JSON.stringify(body)); sendJson(req, res, { saved: name });
      /* vm-pose-recorder-v2: screenshot of the game window beside the dump */
      const shotWin = BrowserWindow.getAllWindows().find(w => !w.isDestroyed() && w.isVisible());
      shotWin?.webContents.capturePage().then(img => fs.writeFileSync(path.join(dir, name.replace(/\.json$/, ".png")), img.toPNG())).catch(e => console.log(`VM POSE shot: ${e}`)); }
    catch (err) { console.log(`VM POSE: ${err}`); res.writeHead(500).end(); }
    return;
  }
  if (isoRunPost) {
    if (req.headers["x-aim-local"] !== "1") { res.writeHead(400).end(); return; }
    const body = await readJsonBody(req, 256 * 1024);
    if (!isoRunValid(body)) { res.writeHead(400).end(); return; }
    const now = new Date(), day = now.toISOString().slice(0, 10), dir = path.join(ISO_RUN_DIR(), day);
    const name = `${now.toISOString().replace(/[:.]/g, "-")}-${body.result}.json`;
    try {
      fs.mkdirSync(dir, { recursive: true });
      const run = { v: 1, hz: 30, dropAt: body.dropAt, timeout: Number.isFinite(body.timeout) ? body.timeout : 13, result: body.result, at: body.at,
        kill: Number.isFinite(body.kill) ? body.kill : null, shieldBroke: body.shieldBroke ? 1 : 0, side: Math.sign(Number(body.side) || 0), saved: now.toISOString(), f: body.f };
      fs.writeFileSync(path.join(dir, name), JSON.stringify(run));
      sendJson(req, res, { saved: name, count: isoRunCount() });
    } catch (err) { console.log(`ISO ULT RUN: ${err}`); res.writeHead(500).end(); }
    return;
  }
  if (lookupPost) {
    const body = await readJsonBody(req);
    const list = Array.isArray(body) ? body : Array.isArray(body?.codes) ? body.codes : [];
    const codes = new Set(list.filter((code) => typeof code === "string").slice(0, 500));
    const cards = await approvedCommunityCards();
    sendJson(req, res, communityFeed.OK(cards.filter((card) => codes.has(card.code))));
    return;
  }
  if (/^\/prod-api\/api\/v1\/public\/val\/aimlab\/pw\/covers\/default-arena(?:-s)?\.jpg$/.test(requested)) {
    res.writeHead(302, { Location: "/local/training-range-thumb.png" }).end();
    return;
  }
  if (requested === "/api/local/workshop/oauth/callback") {
    await finishWorkshopLogin(url, res);
    return;
  }

  // Polls are an online lobby feature; the offline game has no active polls.
  if (requested === "/prod-api/api/v1/public/val/aimlab/polls") {
    sendJson(req, res, { code: "00000", data: { running: [], ended: [] }, msg: "", local: true });
    return;
  }
  // Offline only: no leaderboards (the captured rankings were other players' online
  // scores) and no account; local history is kept by the game in its own storage.
  if (requested.startsWith("/api/local/ranking")) {
    sendJson(req, res, { success: true, mapId: url.searchParams.get("mapId") || "", mode: url.searchParams.get("mode") || "desc", window: "ALL", since: 0, ranking: [] });
    return;
  }
  // The site's lag-report tool ("Performance check" button and its panel) is replaced
  // by the FPS meter in lobby-bar.js; its scripts are served empty.
  if (REMOVED_STYLES.has(requested)) {
    res.writeHead(200, { "Content-Type": "text/css", "Content-Length": 0, "Cache-Control": "no-cache" });
    res.end();
    return;
  }
  if (REMOVED_SCRIPTS.has(requested)) {
    res.writeHead(200, { "Content-Type": "text/javascript", "Content-Length": 0, "Cache-Control": "no-cache" });
    res.end();
    return;
  }
  if (requested === "/api/local/account") {
    sendJson(req, res, { success: true, user: null, scoreSync: null });
    return;
  }
  // The site's scenario editor is replaced by the Studio.
  if (requested === "/aim/studio" || requested.startsWith("/aim/studio/")) {
    res.writeHead(302, { Location: STUDIO_PATH }).end();
    return;
  }
  if (requested === "/studio") {
    res.writeHead(302, { Location: STUDIO_PATH }).end();
    return;
  }
  if (requested.startsWith(STUDIO_PATH)) {
    // vc-ui r11 (creator-vc-v1): the Creator page shares the game's vc-ui fonts, tokens/kit and shared header (.vc-sh).
    const shared = /^\/studio\/vc-ui\/(vc-fonts\.css|vc-theme\.css|shell\.css|drillview\.css|drillview\.js|scene\.js)$/.exec(requested);
    const file = shared ? path.join(__dirname, "vc-ui", shared[1]) : safeJoin(STUDIO_DIR, requested.slice(STUDIO_PATH.length) || "/"); // path-guard-v1
    if (!file || !isFile(file)) {
      res.writeHead(404).end();
      return;
    }
    let body = fs.readFileSync(file);
    // The Studio follows the interface language too (studio-lang-v1): same pack and translator as the game pages.
    if (path.extname(file).toLowerCase() === ".html") {
      body = Buffer.from(body.toString("utf-8").replace(/<head[^>]*>/i, (m) => m + LANG_HEAD), "utf-8");
    }
    res.writeHead(200, { "Content-Type": MIME[path.extname(file).toLowerCase()] || "application/octet-stream", "Content-Length": body.length, "Cache-Control": "no-cache" });
    res.end(req.method === "HEAD" ? undefined : body);
    return;
  }
  // The training list also carries the player's Studio drills (studio-store.js), newest first,
  // and while you record a copycat's run, the recording scene.
  const rec = studio.recording();
  const mine = [reviewPreview, rec, ...studio.all(), ...downloadedList()].filter(Boolean); // workshop-download-v1: downloads last
  // Community pictures from the workshop service: a cover the moderator set
  // (/pw/covers/<code>-<version>[-s].jpg, the address the page builds from coverCode)
  // and a creator's Discord picture (/api/local/workshop/avatar/<code>).
  // player-avatar-v1: a leaderboard player's Discord picture by the handle the board sent
  // (/api/local/workshop/player/<av_key>); the service looks the account up, we never see a Discord ID.
  const picture = /^\/prod-api\/api\/v1\/public\/val\/aimlab\/pw\/covers\/([a-f0-9]{16})-(\d{1,16})(?:-s)?\.jpg$/.exec(requested) ||
    /^\/api\/local\/workshop\/(avatar)\/([a-f0-9]{16})$/.exec(requested) ||
    /^\/api\/local\/workshop\/(player)\/([a-f0-9]{20})$/.exec(requested);
  if (picture) {
    const kind = picture[1] === "avatar" ? "avatar" : picture[1] === "player" ? "player" : "cover";
    const isAvatar = kind !== "cover";
    const found = await workshopPicture(isAvatar ? picture[2] : picture[1], kind, isAvatar ? "" : picture[2]);
    if (!found) { res.writeHead(404, { "Cache-Control": "max-age=600" }).end(); return; }
    res.writeHead(200, { "Content-Type": found.type, "Content-Length": found.bytes.length, "Cache-Control": isAvatar ? "max-age=3600" : "max-age=86400" });
    res.end(found.bytes);
    return;
  }
  if (requested === COMMUNITY_ITEMS || requested === COMMUNITY_ITEMS + "/home" ||
      requested.startsWith(COMMUNITY_ITEMS + "/")) {
    const cards = await approvedCommunityCards();
    let payload;
    if (requested === COMMUNITY_ITEMS + "/home") payload = communityFeed.home(cards);
    else if (requested === COMMUNITY_ITEMS) payload = communityFeed.page(cards, url.searchParams);
    else if (requested.startsWith(COMMUNITY_ITEMS + "/batch/")) {
      const codes = new Set(requested.slice((COMMUNITY_ITEMS + "/batch/").length).split(","));
      payload = communityFeed.OK(cards.filter((card) => codes.has(card.code)));
    } else payload = communityFeed.OK(cards.find((card) => card.code === requested.slice(COMMUNITY_ITEMS.length + 1)) || null);
    sendJson(req, res, payload);
    return;
  }
  if (requested === WORKSHOP_LIST) {
    const [, listFile] = resolve(requested);
    try {
      const list = JSON.parse(fs.readFileSync(listFile, "utf-8"));
      // creator-own-hidden-v1: a Creator drill that has a shuffled lobby version (tools/export-studio-drills.mjs,
      // code = sha256("creator-to-lobby:" + its code)) is left out here, so the main page only shows the shuffled one.
      // It still opens from the Creator (Play) and by its own code.
      const exported = (code) => !!trainingSet.scenes[crypto.createHash("sha256").update(`creator-to-lobby:${code}`).digest("hex").slice(0, 16)];
      const seen = new Set();
      // lobby-hidden-v1: Creator drills listed in <userData>/lobby-hidden.json stay off the main page (still in the Creator).
      let hidden = [];
      try { hidden = JSON.parse(fs.readFileSync(path.join(app.getPath("userData"), "lobby-hidden.json"), "utf-8")); } catch {}
      const hide = new Set(Array.isArray(hidden) ? hidden : []);
      list.data = [...mine.map((e) => e.item).filter((item) => !(item && item.shareCode && (exported(item.shareCode) || hide.has(item.shareCode)))), ...list.data, ...trainingSet.items.map((i) => (drillNames[i.shareCode] ? { ...i, name: drillNames[i.shareCode] } : i))]
        .filter((item) => item && item.shareCode && !seen.has(item.shareCode) && seen.add(item.shareCode));
      sendJson(req, res, list);
      return;
    } catch {}
  }
  // drill-rename-v1: rename a VALORANT Training drill from its lobby card. In this unpacked copy (scenarios/ next to
  // app/) it writes scenarios/<file>.json, i.e. the name the release ships. Everywhere else (players' games) the
  // name is the player's own: <userData>/drill-names.json (drill-names-v1). The Creator drill is not touched.
  if (requested === "/api/local/drill-rename") {
    const code = url.searchParams.get("code") || "";
    const name = (url.searchParams.get("name") || "").replace(/\s+/g, " ").trim().slice(0, 60);
    if (req.headers["x-aim-local"] !== "1" || !/^[a-f0-9]{16}$/.test(code) || !name) { res.writeHead(400).end(); return; }
    const item = trainingSet.items.find((i) => i.shareCode === code);
    if (!item) { sendJson(req, res, { error: "This drill can't be renamed here." }); return; }
    if (trainingSet.items.some((i) => i.shareCode !== code && drillName(i).toLowerCase() === name.toLowerCase())) { sendJson(req, res, { error: "Another drill already has that name." }); return; }
    if (!RENAME_DIR) {
      if (name === item.name) delete drillNames[code]; else drillNames[code] = name;
      try { fs.writeFileSync(DRILL_NAMES_FILE(), JSON.stringify(drillNames)); } catch (err) { sendJson(req, res, { error: "Could not save: " + err.message }); return; }
      sendJson(req, res, { name });
      return;
    }
    try {
      let file = null, data = null, text = "";
      for (const f of fs.readdirSync(RENAME_DIR).filter((f) => f.endsWith(".json"))) {
        text = fs.readFileSync(path.join(RENAME_DIR, f), "utf-8").replace(/^﻿/, "");
        if (!text.includes(code)) continue;
        const d = JSON.parse(text);
        if (d && d.item && d.item.shareCode === code) { file = f; data = d; break; }
      }
      if (!data) { sendJson(req, res, { error: "Scenario file not found." }); return; }
      const indent = (/\n( +|\t)"/.exec(text) || [, ""])[1];
      data.item.name = name;
      if (data.scene) data.scene.name = name;
      fs.writeFileSync(path.join(RENAME_DIR, file), JSON.stringify(data, null, indent) + (text.endsWith("\n") ? "\n" : ""));
      item.name = name;
      if (trainingSet.scenes[code]) trainingSet.scenes[code].name = name;
      sendJson(req, res, { name, file });
    } catch (err) {
      sendJson(req, res, { error: "Could not save: " + err.message });
    }
    return;
  }
  // enemy-rank-v1: lobby cards ask which drills can have an enemy rank (?codes=a,b,...) and save a pick
  // (?code=..&set=<rank>, only with the X-Aim-Local header so another page can't change it).
  // aim-rush-bots-v1: ?code=<card> reads the bot count; with &set=<json> (X-Aim-Local header only) saves it.
  // drill-tweaks-v1: ?code=<drill> reads its round length / headshots-only picks; &set=<json> (X-Aim-Local only) saves.
  if (requested === "/api/local/drill-tweaks") {
    const code = url.searchParams.get("code") || "", set = url.searchParams.get("set");
    if (!drillTweaks.okCode(code)) { res.writeHead(400).end(); return; }
    if (set !== null) {
      if (req.headers["x-aim-local"] !== "1") { res.writeHead(400).end(); return; }
      let t;
      try { t = drillTweaks.clean(JSON.parse(set)); } catch { res.writeHead(400).end(); return; }
      if (Object.keys(t).length) drillTweakPicks[code] = t; else delete drillTweakPicks[code];
      try { fs.writeFileSync(DRILL_TWEAKS_FILE, JSON.stringify(drillTweakPicks)); } catch (err) { console.log(`DRILL TWEAKS: ${err}`); }
    }
    sendJson(req, res, { tweaks: drillTweaks.clean(drillTweakPicks[code]), lengths: drillTweaks.LENGTHS, tracking: drillTweaks.isTracking(trainingSet.scenes[code]) }); // tracking-settings-v1
    return;
  }
  if (requested === "/api/local/aim-rush-room") {
    const code = url.searchParams.get("code") || "", set = url.searchParams.get("set");
    if (!aimRushRoom.isCard(code)) { res.writeHead(404).end(); return; }
    if (set !== null) {
      if (req.headers["x-aim-local"] !== "1") { res.writeHead(400).end(); return; }
      let picks;
      try { picks = JSON.parse(set); } catch { res.writeHead(400).end(); return; }
      aimRushPicks[code] = aimRushRoom.clean(picks);
      try { fs.writeFileSync(AIM_RUSH_ROOM_FILE, JSON.stringify(aimRushPicks)); } catch (err) { console.log(`AIM RUSH ROOM: ${err}`); }
    }
    sendJson(req, res, { picks: aimRushRoom.clean(aimRushPicks[code]), max: aimRushRoom.MAX });
    return;
  }
  // workshop-3d-v1: start, bots and blocks of a workshop drill for its 3D card picture. Online drills are read
  // once and kept in <userData>/drill-3d/, so the cards cost no workshop reads after the first look.
  if (requested === "/api/local/drill-3d") {
    const code = url.searchParams.get("code") || "", ver = String(url.searchParams.get("v") || "1").replace(/[^0-9a-z-]/gi, "").slice(0, 24);
    if (!/^[a-f0-9]{16}$/i.test(code)) { res.writeHead(400).end(); return; }
    const file = path.join(DRILL_3D_DIR(), `${code}-${ver}.json`);
    const own = mine.find((e) => e.item.shareCode === code);
    // publish-cover-v1: your own Studio drills can change at any time, so they are never read from or kept on disk
    if (!own) try { sendJson(req, res, JSON.parse(fs.readFileSync(file, "utf-8"))); return; } catch {}
    let scene = own ? own.scene : trainingSet.scenes[code] || null;
    if (!scene) { const f = resolve(SCENE_PREFIX + code)[1]; if (f) try { const j = JSON.parse(fs.readFileSync(f, "utf-8")); scene = j && j.data ? j.data : j; } catch {} }
    if (!scene) scene = await workshopRead("/v1/scenes/" + code);
    let out = null;
    try { out = scene && drill3d.shape(scene); } catch (err) { console.log(`DRILL 3D ${code}: ${err.message}`); }
    if (!out) { res.writeHead(404).end(); return; }
    if (!own) try { fs.mkdirSync(DRILL_3D_DIR(), { recursive: true }); fs.writeFileSync(file, JSON.stringify(out)); } catch {}
    sendJson(req, res, out);
    return;
  }
  if (requested === "/api/local/enemy-rank" || requested === "/api/local/drill-plan") {
    const local = (code) => {
      const own = mine.find((e) => e.item.shareCode === code);
      if (own) return own.scene;
      if (trainingSet.scenes[code]) return trainingSet.scenes[code];
      const file = /^[a-z0-9-]{1,64}$/i.test(code) && resolve(SCENE_PREFIX + code)[1];
      if (!file) return null;
      try { const j = JSON.parse(fs.readFileSync(file, "utf-8")); return j && j.data ? j.data : j; } catch { return null; }
    };
    const set = url.searchParams.get("set"), code = url.searchParams.get("code") || "";
    if (requested === "/api/local/drill-plan") {
      const scene = /^[a-z0-9-]{1,64}$/i.test(code) && local(code);
      if (!scene) { res.writeHead(404).end(); return; }
      let out = null;
      try { out = drillPlan.plan(scene); } catch (err) { console.log(`DRILL PLAN ${code}: ${err.message}`); }
      sendJson(req, res, out || { error: "No plan." });
      return;
    }
    if (set !== null) {
      if (req.headers["x-aim-local"] !== "1" || !enemyRank.isRank(set) || !/^[a-z0-9-]{1,64}$/i.test(code)) { res.writeHead(400).end(); return; }
      let scene = local(code);
      if (RENAME_DIR && trainingSet.scenes[code] && scene && enemyRank.info(scene).eligible) {
        try {
          if (enemyRank.info(scene).made !== set) {
            const job = creatorExports.then(() => setDefaultRank(code, set));
            creatorExports = job.catch(() => {});
            await job;
          }
          delete enemyRanks[code];
          saveEnemyRanks();
          scene = local(code);
          const info = enemyRank.info(scene);
          sendJson(req, res, { [code]: { ...info, isNew: !!scene.aimShuffle, renamable: true, saved: info.made === set } });
        } catch (err) {
          sendJson(req, res, { error: "Rank not saved: " + err.message });
        }
        return;
      }
      const made = scene ? enemyRank.info(scene).made : null;
      if (made && set === made) delete enemyRanks[code]; else enemyRanks[code] = set;
      saveEnemyRanks();
      sendJson(req, res, { [code]: scene ? enemyRank.info(scene, enemyRanks[code]) : { eligible: true, rank: set } });
      return;
    }
    const out = {};
    for (const c of (url.searchParams.get("codes") || "").split(",").slice(0, 200)) {
      if (!/^[a-z0-9-]{1,64}$/i.test(c)) continue;
      const scene = local(c);
      out[c] = scene ? enemyRank.info(scene, enemyRanks[c]) : { eligible: false };
      // new-drill-tag-v1: the drills exported from the Creator (they carry aimShuffle) get a NEW tag on their card.
      if (scene && scene.aimShuffle && trainingSet.scenes[c]) out[c].isNew = true;
      if (trainingSet.scenes[c]) out[c].renamable = true;
      // heal-text-v1: the first rank that refills HP on a kill (enemy-rank.js rankRules), for the card text.
      if (scene && out[c].eligible) out[c].healFrom = enemyRank.healFrom(scene, (trainingSet.items.find((i) => i.shareCode === c) || mine.find((e) => e.item.shareCode === c)?.item || {}).type);
    }
    sendJson(req, res, { canRename: true, ranks: enemyRank.RANKS.map(([id, name, r, color]) => ({ id, name, color, reaction: r ? r.reaction : null, heads: r ? r.heads : false })), cards: out });
    return;
  }
  if (requested.startsWith(SCENE_PREFIX)) {
    const code = requested.slice(SCENE_PREFIX.length);
    const own = mine.find((e) => e.item.shareCode === code);
    const bundled = trainingSet.scenes[code];
    // The game's own scenes have the same 16-character codes and are files in this copy:
    // they are served from disk below, never asked of (or replaced by) the online service.
    const shipped = !own && !bundled && resolve(requested)[1];
    const online = !own && !bundled && !shipped && /^[a-f0-9]{16}$/i.test(code) ? await workshopRead("/v1/scenes/" + code) : null;
    let scene = own ? own.scene : bundled || online;
    if (bundled && aimRushRoom.isCard(code)) scene = aimRushRoom.apply(scene, aimRushPicks[code]); // aim-rush-bots-v1
    if (bundled && drillNames[code]) scene = { ...scene, name: drillNames[code] }; // drill-names-v1
    if (scene) {
      servedChanges.set(code, drillChanges(code, scene)); // score-gate-v1
      if (own && own.downloaded) servedCopies.set(code, own.scene); else servedCopies.delete(code); // score-gate-v2
      servedLocks.set(code, lockOf(scene)); // drill-locks-v1
      // Remember the actual scene before shuffleScene removes its groups, including Studio and Workshop.
      if (scene.aimShuffle) servedShuffles.set(code, scene.aimShuffle);
      else servedShuffles.delete(code);
      sendJson(req, res, { code: "00000", data: drillTweaks.apply(enemyRank.sceneWithRank(drillShuffle.shuffleScene(scene, Math.random, code),enemyRanks[code], enemyRank.isHoldSite(scene, (trainingSet.items.find((i) => i.shareCode === code) || own?.item || {}).type), !!own && !own.downloaded), drillTweakPicks[code]), msg: "", local: true });
      return;
    }
    // enemy-rank-v1: a shipped scene file with a picked rank is sent with the rank applied.
    if (shipped) { // rank-rules-v1: the rank's rules apply to the game's own drills too, picked or not
      try {
        const j = JSON.parse(fs.readFileSync(shipped, "utf-8"));
        if (j && j.data) { servedChanges.set(code, drillChanges(code, j.data)); sendJson(req, res, { ...j, data: drillTweaks.apply(enemyRank.sceneWithRank(j.data, enemyRanks[code]), drillTweakPicks[code]) }); return; }
      } catch {}
    }
  }
  if (requested === "/api/local/local-agents") {
    sendJson(req, res, localAgents(LOCAL_AGENT_DIR));
    return;
  }
  // collection-large-v1: the Collection stage's large stills, drawn on this PC from the installed packs
  // (native/assets-local/collection-large, never in git). Missing ones 404 and the stage keeps the small picture.
  if (requested.startsWith(COLLECTION_LARGE)) {
    const file = safeJoin(path.join(LOCAL_AGENT_DIR, "assets-local", "collection-large"), requested.slice(COLLECTION_LARGE.length), "");
    if (!file || !isFile(file)) { res.writeHead(404).end(); return; }
    const body = fs.readFileSync(file);
    res.writeHead(200, { "Content-Type": MIME[path.extname(file).toLowerCase()] || "application/octet-stream", "Content-Length": body.length, "Cache-Control": "no-cache" });
    res.end(req.method === "HEAD" ? undefined : body);
    return;
  }
  const agentFile = localAgentFile(LOCAL_AGENT_DIR, requested);
  if (agentFile) {
    const body = fs.readFileSync(agentFile);
    res.writeHead(200, { "Content-Type": MIME[path.extname(agentFile)] || "application/octet-stream", "Content-Length": body.length, "Cache-Control": "no-cache" });
    res.end(req.method === "HEAD" ? undefined : body);
    return;
  }
  if (requested.endsWith(SHOT_LOOP_FILE)) {
    const override = safeJoin(MODS, requested, ""); // path-guard-v1
    const file = override && isFile(override) ? override : resolve(requested)[1];
    if (file) {
      const source = fs.readFileSync(file, "utf-8");
      if (!source.includes(SHOT_LOOP_FROM)) console.log("SHOT GRAPH: frame loop changed, graph gets no shots");
      const body = Buffer.from(source.replace(SHOT_LOOP_FROM, SHOT_LOOP_TO), "utf-8");
      res.writeHead(200, { "Content-Type": "text/javascript", "Content-Length": body.length, "Cache-Control": "no-cache" });
      res.end(req.method === "HEAD" ? undefined : body);
      return;
    }
  }
  if (requested.startsWith(LANG_PACK)) {
    const code = requested.slice(LANG_PACK.length).replace(/\.js$/, "");
    if (!LANG_CODES.includes(code) || code === "en") {
      res.writeHead(404).end();
      return;
    }
    const body = langScript(code);
    res.writeHead(200, { "Content-Type": "text/javascript", "Content-Length": body.length, "Cache-Control": "no-cache" });
    res.end(req.method === "HEAD" ? undefined : body);
    return;
  }
  const mod = safeJoin(MODS, requested, ""); // path-guard-v1
  if (mod && isFile(mod)) {
    const body = requested.endsWith(RUN_VIEW_FILE)
      ? Buffer.from(markSceneTitles(fs.readFileSync(mod, "utf-8")), "utf-8")
      : fs.readFileSync(mod);
    res.writeHead(200, {
      "Content-Type": MIME[path.extname(mod).toLowerCase()] || "application/octet-stream",
      "Content-Length": body.length,
      "Cache-Control": "no-cache",
    });
    res.end(req.method === "HEAD" ? undefined : body);
    return;
  }
  const [urlPath, file] = resolve(req.url);
  if (file === null) {
    if (urlPath === "/" || urlPath === "/index.html") {
      res.writeHead(302, { Location: START_PATH }).end();
      return;
    }
    console.log(`MISSING: ${urlPath}`);
    res.writeHead(404, { "Content-Type": "text/html" }).end("<h1>404 Not Found</h1>");
    return;
  }
  const info = meta[urlPath] || {};
  let mime = info.mime || MIME[path.extname(file).toLowerCase()];
  if (!mime) mime = path.basename(urlPath).includes(".") ? "application/octet-stream" : "text/html";
  let data = fs.readFileSync(file);
  // Game pages load the chosen interface language first (LANG_HEAD); the Studio gets it above.
  if (/^\/aim(\/|$)/.test(urlPath) && mime.startsWith("text/html")) {
    data = Buffer.from(data.toString("utf-8").replace(/<head[^>]*>/i, (m) => m + LANG_HEAD), "utf-8");
  }
  if (/^\/aim\/?$/.test(urlPath) && mime.startsWith("text/html") && !/Electron\//.test(req.headers["user-agent"] || "")) {
    data = Buffer.from(themedForBrowser(data.toString("utf-8")), "utf-8");
  }
  res.writeHead(200, {
    "Content-Type": mime,
    "Content-Length": data.length,
    "Cache-Control": "no-cache",
    ...(info.headers || {}),
  });
  res.end(req.method === "HEAD" ? undefined : data);
}

function startServer() {
  return new Promise((resolveStart, rejectStart) => {
    const server = http.createServer(handle);
    server.once("error", rejectStart);
    server.listen(PORT, HOST, () => resolveStart(server));
  });
}

function isLocal(url) {
  try {
    const u = new URL(url);
    return (u.hostname === "localhost" || u.hostname === HOST) && Number(u.port) === PORT;
  } catch {
    return false;
  }
}

const { uiScale } = require("./ui-scale.js");
function createWindow(url) {
  // fullscreen-start-v1 (16 Dec 2026): made fullscreen from the start for Display mode 0/1. It used to open
  // maximized and switch to fullscreen right after showing, and that resize held up the loading screen.
  const startFull = displayMode() !== 2;
  const win = new BrowserWindow({
    show: false,
    fullscreen: startFull && process.platform !== "darwin", // mac-main.cjs: set when shown
    backgroundColor: "#0f1923",
    icon: path.join(__dirname, "build", "icon.ico"),
    webPreferences: { backgroundThrottling: false, preload: path.join(__dirname, "preload.js") },
  });
  if (!startFull) win.maximize();
  // ui-scale-v1: the pages are laid out for 1920x1080. A bigger window shows the same layout bigger, instead of the same
  // small text with more empty space (2560x1440 = 133%). Smaller windows keep 100%. The Studio is an editor: more room helps it.
  const fitScale = () => {
    if (win.isDestroyed() || win.webContents.isDestroyed()) return;
    let studio = false; try { studio = /^\/(aim\/)?studio(\/|$)/.test(new URL(win.webContents.getURL()).pathname); } catch {}
    const [w, h] = win.getContentSize(), to = studio ? 1 : uiScale(w, h);
    if (Math.abs(win.webContents.getZoomFactor() - to) > 0.004) win.webContents.setZoomFactor(to);
  };
  for (const event of ["resize", "enter-full-screen", "leave-full-screen", "restore"]) win.on(event, fitScale);
  for (const event of ["did-navigate", "dom-ready"]) win.webContents.on(event, fitScale);
  // Game pages: show the window once the theme and startup screen are in, so the
  // half-loaded lobby never flashes first. The fallback keeps it from staying hidden.
  let shown = false;
  const show = () => {
    if (!shown && !win.isDestroyed()) { shown = true; win.show(); applyDisplayMode(win); }
  };
  win.once("ready-to-show", () => setTimeout(show, new URL(url).pathname.startsWith(STUDIO_PATH) ? 0 : 3000));
  // alt-tab-relock-v1 (16 Dec 2026): a tester could not get back into the game after Alt+Tab. When the window
  // gets the foreground back, the page gets the keyboard too (Electron can leave it with the window frame only),
  // and a window that was fullscreen before it was minimized is fullscreen again after restore.
  let fullBeforeMinimize = false;
  win.on("minimize", () => { fullBeforeMinimize = win.isFullScreen(); });
  win.on("restore", () => {
    if (fullBeforeMinimize && !win.isFullScreen() && displayMode() !== 2) win.setFullScreen(true);
  });
  win.on("focus", () => {
    if (!win.webContents.isDestroyed() && !win.webContents.isFocused()) win.webContents.focus();
  });
  win.webContents.on("dom-ready", () => {
    // The Studio is a page of its own with its own look; it gets only the loading screen (creator-loading-v1).
    const pagePath = new URL(win.webContents.getURL()).pathname;
    if (pagePath.startsWith(STUDIO_PATH)) {
      win.webContents.mainFrame.executeJavaScript(STARTUP_SCREEN_RUN).catch((err) => console.log(`STARTUP SCREEN: ${err}`)).finally(show);
      return;
    }
    // webContents.executeJavaScript waits until the whole page has stopped loading (every
    // image and late module), seconds after this. The startup screen is run on the main
    // frame instead, which runs now, so the window opens on it rather than a blank page.
    Promise.all([
      win.webContents.insertCSS(HIDE_CSS),
      win.webContents.insertCSS(UI_CSS),
      win.webContents.mainFrame.executeJavaScript("window.__aimLang?.code")
        .catch(() => "en").then(code => win.webContents.insertCSS(themeFor(code))),
      win.webContents.insertCSS(OFFLINE_CSS),
      win.webContents.insertCSS(VALORANT_IMPORT_CSS),
      win.webContents.insertCSS(RELEASE_UPDATES_CSS),
      win.webContents.mainFrame.executeJavaScript(STARTUP_SCREEN_RUN).catch((err) => console.log(`STARTUP SCREEN: ${err}`)),
    ]).catch(() => {}).finally(show);
    win.webContents.executeJavaScript(UI_SCRIPT_BATCH).catch((err) => console.log(`UI SCRIPTS: ${err}`));
  });

  win.webContents.on("before-input-event", (event, input) => {
    if (input.type !== "keyDown") return;
    if (input.key === "F11") {
      win.setFullScreen(!win.isFullScreen());
      event.preventDefault();
    } else if (input.key === "F12" && !app.isPackaged) { // no-devtools-release-v1: DevTools only when run from source
      win.webContents.toggleDevTools();
      event.preventDefault();
    }
  });

  // Game pages (e.g. the studio opening in a new tab) replace the current page
  // in this window; everything else goes to the normal browser.
  win.webContents.setWindowOpenHandler(({ url: target }) => {
    if (isLocal(target)) {
      // creator-loading-v1: opening the Creator shows its loading cover first, so the jump isn't flat.
      const creator = /^\/(studio(\/|$)|aim\/studio(\/|$))/.test(new URL(target).pathname);
      if (creator) {
        // Resolves once the cover is drawn (startup-screen.js); at most 600 ms either way.
        Promise.race([win.webContents.executeJavaScript("window.__aimLoadingCover ? window.__aimLoadingCover() : 0"), new Promise((r) => setTimeout(r, 600))])
          .catch(() => {}).finally(() => { if (!win.isDestroyed()) win.loadURL(target); });
      } else setImmediate(() => win.loadURL(target));
    } else if (/^https?:/i.test(target)) {
      shell.openExternal(target);
    }
    return { action: "deny" };
  });
  win.webContents.on("will-navigate", (event, target) => {
    if (!isLocal(target)) {
      event.preventDefault();
      if (/^https?:/i.test(target)) shell.openExternal(target);
    }
  });

  win.loadURL(url);
  return win;
}

// Game fullscreen requests (from preload.js) become window fullscreen; F11 leaves it.
// tester-settings-v1 (11 Dec 2026): a tester zip ships tester-settings.json (localStorage key -> string) next to
// app/; preload.js writes those values once for a brand-new profile. No file (every normal copy) = nothing.
ipcMain.on("aim:tester-settings", (event) => {
  let seed = null;
  try {
    const raw = JSON.parse(fs.readFileSync(path.join(__dirname, "..", "tester-settings.json"), "utf8"));
    if (raw && typeof raw === "object" && !Array.isArray(raw)) {
      seed = Object.fromEntries(Object.entries(raw).filter(([k, v]) => typeof k === "string" && typeof v === "string"));
    }
  } catch {}
  event.returnValue = seed;
});

ipcMain.on("aim:fullscreen", (event) => {
  const win = BrowserWindow.fromWebContents(event.sender);
  if (win && !win.isFullScreen() && displayMode() !== 2) win.setFullScreen(true); // display-mode-v1: Windowed stays a window
});

// exit-button-v1 (exit-button.js): only the trainer's own window may close the app.
ipcMain.on("aim:app:quit", (event) => {
  if (mainWindow && event.sender === mainWindow.webContents) app.quit();
});

// build-label-v1: app/build.json {"commit","date"} is written when a build is installed; "" without it.
function buildLabel() {
  try {
    const { commit, date } = JSON.parse(fs.readFileSync(path.join(__dirname, "build.json"), "utf8"));
    return [commit, date].filter((v) => typeof v === "string" && /^[\w .:-]{1,24}$/.test(v)).join(" · ");
  } catch { return ""; }
}

// Desktop shell info for window.aimDesktop (preload.js): VSync state and the
// refresh rate of each display, which the game's frame settings show.
ipcMain.on("aim:shell:info", (event) => {
  const win = BrowserWindow.fromWebContents(event.sender);
  const current = win ? screen.getDisplayMatching(win.getBounds()) : screen.getPrimaryDisplay();
  const primary = screen.getPrimaryDisplay();
  event.returnValue = {
    version: app.getVersion(),
    build: buildLabel(),
    vsync: VSYNC,
    vsyncSaved: false,
    installed: app.isPackaged, // release-no-test-keys-v1
    displays: screen.getAllDisplays().map((d) => ({
      hz: Math.round(d.displayFrequency) || null,
      current: d.id === current.id,
      primary: d.id === primary.id,
    })),
  };
});
// Slow-frame reports from frame-log.js, one file per round.
// upgrade-safety-v1: an installed build has no test profile; its diagnostic files go under the player's
// data folder (path.join(undefined, ...) would stop the game at startup).
const DIAGNOSTICS_ROOT = process.env.AIM_PROFILE || path.join(app.getPath("userData"), "diagnostics");
const FRAME_LOG_DIR = path.join(DIAGNOSTICS_ROOT, "frame-logs");
require("./preparation-error-log.cjs").registerPreparationErrorLog({
  ipcMain, root: path.join(DIAGNOSTICS_ROOT, "preparation-errors"), isLocal,
});
require("./performance-recorder.cjs").registerPerformanceRecorder({
  ipcMain, app, screen, root: app.isPackaged ? path.join(DIAGNOSTICS_ROOT, "performance-runs") : path.join(TEST_ROOT, "test-data", "performance-runs"), vsync: () => VSYNC,
});
ipcMain.on("aim:frame-log", (_event, report) => {
  try {
    fs.mkdirSync(FRAME_LOG_DIR, { recursive: true });
    // The name comes from the page: keep it a plain file name inside the log folder.
    const name = String(report?.startedAt || new Date().toISOString()).replace(/[^0-9A-Za-z_-]/g, "-").slice(0, 80);
    fs.writeFileSync(path.join(FRAME_LOG_DIR, `${name}.json`), JSON.stringify(report, null, 1));
  } catch (err) {
    console.log(`FRAME LOG: ${err}`);
  }
});
// The portable build runs from a temporary copy, so relaunch the .exe itself. Settings
// saved in the page's localStorage just before (map culling) are flushed first, since
// app.exit skips Chromium's normal shutdown.
ipcMain.on("aim:shell:restart", () => {
  const exe = process.env.PORTABLE_EXECUTABLE_FILE;
  session.defaultSession.flushStorageData();
  app.relaunch(exe ? { execPath: exe } : undefined);
  app.exit(0);
});

app.on("second-instance", () => {
  if (!mainWindow) return;
  if (mainWindow.isMinimized()) mainWindow.restore();
  mainWindow.focus();
});

// Player data backups (backups.js): restore a scheduled backup, then back up, before the window opens.
backups.register(ipcMain, () => mainWindow);
// VALORANT import (from 1.3.0): file picker for the settings files; VSync is saved like the shell's own setting.
require("./valorant-import-ipc").register(() => mainWindow, on => {
  shellSettings.vsync = on === true;
  fs.writeFileSync(SHELL_FILE, JSON.stringify(shellSettings, null, 2));
});
studio.register(ipcMain);
ipcMain.handle("aim:workshop:login", async () => {
  const health = await workshopRequest("/v1/health");
  if (health.mode !== "auth-gated") {
    throw new Error("The workshop service is outdated. Restart or redeploy it first.");
  }
  const state = crypto.randomBytes(24).toString("base64url");
  const verifier = crypto.randomBytes(32).toString("base64url");
  const challenge = crypto.createHash("sha256").update(verifier).digest("base64url");
  oauthPending = { state, verifier, started: Date.now() };
  const url = new URL("https://discord.com/oauth2/authorize");
  for (const [key, value] of Object.entries({
    response_type: "code", client_id: DISCORD_CLIENT_ID, scope: "identify",
    redirect_uri: WORKSHOP_REDIRECT, state, code_challenge: challenge, code_challenge_method: "S256",
  })) url.searchParams.set(key, value);
  await shell.openExternal(url.toString());
  return { opened: true };
});
ipcMain.handle("aim:workshop:status", async () => {
  try { return await workshopRequest("/v1/me", { authorized: true }); }
  catch (error) {
    // Expired or refused: the saved session is useless, remove it.
    if (error.status === 401) { try { forgetWorkshopSession(); } catch {} return { user: null }; }
    // Service not reached: still signed in on this machine, so Sign out stays available
    // and Publish reports the connection instead of opening Discord again.
    const saved = savedWorkshopSession();
    return saved?.user ? { user: saved.user, offline: true } : { user: null };
  }
});
// supporter-perks-v1 (15 Dec 2026): a supporter picks the colour their name, ring and row bar are drawn in.
// The service refuses the call for everyone else, so this only passes the key through.
ipcMain.handle("aim:workshop:setPerk", async (_event, perk) => {
  if (typeof perk !== "string" || !/^[a-z]{3,12}$/.test(perk)) throw new Error("Unknown colour.");
  return workshopRequest("/v1/me/perk", { method: "POST", body: { perk }, authorized: true });
});
// supporter-title-v1: the supporter's title ("" = none); the service checks it against its fixed list.
ipcMain.handle("aim:workshop:setTitle", async (_event, title) => {
  if (typeof title !== "string" || title.length > 40) throw new Error("Unknown title.");
  return workshopRequest("/v1/me/title", { method: "POST", body: { title }, authorized: true });
});
ipcMain.handle("aim:workshop:logout", () => {
  oauthPending = null;
  forgetWorkshopSession();
  return { user: null };
});
// Hit sound: the player's own file. Copied into the profile so moving the original doesn't break it.
const HIT_SOUND_DIR = path.join(app.getPath("userData"), "custom-sounds");
const HIT_SOUND_META = path.join(HIT_SOUND_DIR, "hit.json");
const HIT_SOUND_TYPES = { ".ogg": "audio/ogg", ".mp3": "audio/mpeg", ".wav": "audio/wav" };
ipcMain.handle("aim:hitsound:pick", async (event, locale) => {
  const ru = locale === "ru";
  const owner = BrowserWindow.fromWebContents(event.sender) || undefined;
  const picked = await dialog.showOpenDialog(owner, { title: ru ? "Выберите звук попадания" : "Choose a hit sound",
    properties: ["openFile"], filters: [{ name: ru ? "Аудиофайлы" : "Sound files", extensions: ["ogg", "mp3", "wav"] }] });
  if (picked.canceled || !picked.filePaths[0]) return { canceled: true };
  const source = picked.filePaths[0], ext = path.extname(source).toLowerCase();
  if (!HIT_SOUND_TYPES[ext]) return { error: "Use an .ogg, .mp3 or .wav file" };
  const size = fs.statSync(source).size;
  if (size === 0) return { error: "That file is empty" };
  if (size > 1024 * 1024) return { error: "That file is " + (size / 1048576).toFixed(1) + " MB; the limit is 1 MB" };
  fs.mkdirSync(HIT_SOUND_DIR, { recursive: true });
  for (const old of fs.readdirSync(HIT_SOUND_DIR)) if (/^hit\.(ogg|mp3|wav)$/.test(old)) fs.rmSync(path.join(HIT_SOUND_DIR, old), { force: true });
  fs.copyFileSync(source, path.join(HIT_SOUND_DIR, "hit" + ext));
  fs.writeFileSync(HIT_SOUND_META, JSON.stringify({ name: path.basename(source), file: "hit" + ext }));
  return { name: path.basename(source) };
});
ipcMain.handle("aim:hitsound:read", () => {
  try {
    const meta = JSON.parse(fs.readFileSync(HIT_SOUND_META, "utf-8"));
    if (!/^hit\.(ogg|mp3|wav)$/.test(meta.file || "")) return null;
    const bytes = fs.readFileSync(path.join(HIT_SOUND_DIR, meta.file));
    if (bytes.length === 0 || bytes.length > 1024 * 1024) return null;
    return { name: String(meta.name || meta.file).slice(0, 120), data: bytes.toString("base64") };
  } catch { return null; }
});
// The player's Discord picture. The game window may not load web images (every
// non-local request is blocked), so the picture is fetched here and handed over
// as a small data URL. One picture is kept for the session.
let workshopAvatarCache = null;
ipcMain.handle("aim:workshop:avatar", async () => {
  const user = savedWorkshopSession()?.user;
  if (!user || !/^\d{16,22}$/.test(user.id || "") || !/^[a-z0-9_]{1,40}$/i.test(user.avatar || "")) return { data: null };
  const key = user.id + "/" + user.avatar;
  if (workshopAvatarCache?.key === key) return { data: workshopAvatarCache.data };
  try {
    const response = await fetch(`https://cdn.discordapp.com/avatars/${user.id}/${user.avatar}.png?size=64`,
      { signal: AbortSignal.timeout(10000) });
    if (!response.ok || !(response.headers.get("content-type") || "").startsWith("image/")) return { data: null };
    const bytes = Buffer.from(await response.arrayBuffer());
    if (bytes.length === 0 || bytes.length > 300000) return { data: null };
    workshopAvatarCache = { key, data: "data:image/png;base64," + bytes.toString("base64") };
    return { data: workshopAvatarCache.data };
  } catch { return { data: null }; }
});
// Pictures (covers, creator avatars) fetched from the workshop service and kept for a while;
// a missing picture is remembered too, so a card without one costs one request.
const workshopPictures = new Map();
const WORKSHOP_PICTURE_DIR = () => path.join(app.getPath("userData"), "workshop-pictures");
async function workshopPicture(code, kind, version) {
  const key = kind + ":" + code + ":" + version;
  const kept = workshopPictures.get(key);
  if (kept && Date.now() - kept.at < (kind === "avatar" ? 600000 : kind === "player" ? 3600000 : 86400000)) return kept.value;
  // cover-cache-v1 (11 Dec 2026): a cover never changes for its version, so it is kept on disk. Every start used to
  // download all ~270 covers again (~0.17 s each, 6 at a time = several seconds before the Workshop filled in).
  // player-avatar-v1: player pictures are kept on disk too (a full board is ~100 of them), re-read for a day.
  const file = kind === "cover" && version ? path.join(WORKSHOP_PICTURE_DIR(), code + "-" + version + ".bin")
    : kind === "player" ? path.join(WORKSHOP_PICTURE_DIR(), "p-" + code + ".bin") : null;
  if (file) {
    try {
      const fresh = kind !== "player" || Date.now() - fs.statSync(file).mtimeMs < 86400000;
      const buf = fresh ? fs.readFileSync(file) : null, at = buf ? buf.indexOf(10) : -1;
      if (at > 0) {
        const value = { type: buf.subarray(0, at).toString(), bytes: buf.subarray(at + 1) };
        workshopPictures.set(key, { at: Date.now(), value });
        return value;
      }
    } catch {}
  }
  let value = null;
  try {
    const path_ = kind === "player" ? "/v1/avatar/" + code : "/v1/workshop/" + code + "/" + kind;
    const response = await fetch(WORKSHOP_API_BASE + path_, { signal: AbortSignal.timeout(8000) });
    const type = response.headers.get("content-type") || "";
    if (response.ok && /^image\/(png|jpeg|webp|gif)$/.test(type)) {
      const bytes = Buffer.from(await response.arrayBuffer());
      if (bytes.length > 0 && bytes.length <= 300000) value = { type, bytes };
    }
  } catch { return null; } // not reached: try again next time
  if (file && value) try {
    fs.mkdirSync(WORKSHOP_PICTURE_DIR(), { recursive: true });
    fs.writeFileSync(file, Buffer.concat([Buffer.from(value.type + "\n"), value.bytes]));
  } catch {}
  // cover-cache-v1: drop the oldest entry instead of all of them (the catalog alone has more than 300 pictures).
  if (workshopPictures.size >= 1000) workshopPictures.delete(workshopPictures.keys().next().value);
  workshopPictures.set(key, { at: Date.now(), value });
  return value;
}
// Like count and whether the signed-in player liked this drill.
ipcMain.handle("aim:workshop:likeState", (_event, code) => {
  if (!/^[a-f0-9]{16}$/i.test(String(code || ""))) throw new Error("Invalid drill.");
  return workshopRequest("/v1/workshop/" + String(code).toLowerCase() + "/like", { authorized: !!savedWorkshopSession()?.token });
});
// Leaderboard: top 5 and your own best for a drill; send a finished round (kept only if it beats your best).
// Refresh button in the Community Workshop: forget the shared catalog so the next read asks the service.
ipcMain.handle("aim:workshop:refresh", () => { communityCache = { at: 0, promise: null }; return true; });
// score-best-only-v1 (2 Dec 2026): a round is sent only when it beats the player's best the game already knows (from
// the board read when the drill opened, or the last send). The service kept only the best anyway, and sending every
// round hit its 600-rounds-per-network-a-day limit ("Too many rounds sent from this network today").
const scoreBoards = new Map(); // code -> { account, board } (the last board read for the signed-in account)
const keepBoard = (code, board) => {
  if (board && typeof board === "object") scoreBoards.set(code, { account: savedWorkshopSession()?.user?.id || null, board });
  return board;
};
// workshop-download-v1: download (on) or remove (off) a published drill; list = codes downloaded on this computer.
ipcMain.handle("aim:workshop:downloads", () => [...downloads().keys()]);
function saveDownload(code, item, scene) {
  const file = path.join(DOWNLOAD_DIR(), code + ".json");
  const entry = { item: { ...item, sort: 90 }, scene, at: Date.now() };
  fs.mkdirSync(DOWNLOAD_DIR(), { recursive: true });
  const temp = file + ".tmp";
  fs.writeFileSync(temp, JSON.stringify(entry));
  fs.renameSync(temp, file);
  downloads().set(code, { ...entry, downloaded: true });
}
ipcMain.handle("aim:workshop:download", async (_event, code, on) => {
  if (!/^[a-f0-9]{16}$/i.test(String(code || ""))) throw new Error("Invalid drill.");
  code = String(code).toLowerCase();
  const file = path.join(DOWNLOAD_DIR(), code + ".json");
  if (!on) {
    downloads().delete(code);
    try { fs.unlinkSync(file); } catch {}
    return { code, downloaded: false };
  }
  return downloadDrill(code);
});
async function downloadDrill(code) {
  if (downloads().has(code)) return { code, downloaded: true };
  if (!communityItems.has(code)) await approvedCommunityCards();
  const item = communityItems.get(code);
  if (!item) throw new Error("This drill is not in the Community Workshop any more.");
  const scene = communitySceneCache.get(code) || await workshopRead("/v1/scenes/" + code);
  if (!scene) throw new Error("The drill could not be downloaded. Check your connection and try again.");
  saveDownload(code, item, scene);
  return { code, downloaded: true };
}
// playlist-share-v1 (5 Dec 2026): share a playlist as a short code (PL-XXXXXXXX) on the workshop service. Your own Creator
// drills (and drills you got from someone's shared playlist) travel inside it; official and Community drills go by code.
const haveDrill = (code) => !!(resolve(SCENE_PREFIX + code)[1] /* the game's own scenes, e.g. Target Workshop tasks */ || trainingSet.scenes[code] || trainingSet.items.some((i) => i.shareCode === code) || downloads().has(code) || studio.all().some((e) => e.item.shareCode === code));
ipcMain.handle("aim:playlist:share", async (_event, pl) => {
  if (!pl || typeof pl !== "object" || !Array.isArray(pl.items)) throw new Error("Invalid playlist.");
  const items = pl.items.slice(0, 20).filter((i) => i && /^[a-f0-9]{16}$/i.test(String(i.code || ""))).map((i) => ({ code: String(i.code).toLowerCase(), rounds: i.rounds, ...(i.rank ? { rank: String(i.rank) } : {}) }));
  if (!items.length) throw new Error("Add a drill first.");
  const drills = {}, own = studio.all();
  for (const { code } of items) {
    if (drills[code]) continue;
    const entry = own.find((e) => e.item.shareCode === code) || (downloads().get(code)?.item?.shared ? downloads().get(code) : null);
    if (!entry) continue;
    const doc = typeof entry.scene.doc === "string" ? JSON.parse(entry.scene.doc) : entry.scene.doc;
    drills[code] = { title: String(entry.item.name || "My drill").slice(0, 80), description: String(entry.item.description || "").slice(0, 500), doc };
  }
  return workshopRequest("/v1/playlists", { method: "POST", authorized: true, body: { name: String(pl.name || "").slice(0, 60), items, drills } });
});
// Read a shared playlist and put every drill it needs on this computer (My scenarios). Returns the playlist and the
// codes that could not be fetched.
ipcMain.handle("aim:playlist:get", async (_event, raw) => {
  const code = String(raw || "").trim();
  if (!/^PL-?[2-9A-HJKMNP-Z]{8}$/i.test(code)) throw new Error("That is not a playlist code.");
  const pl = await workshopRequest("/v1/playlists/" + encodeURIComponent(code.toUpperCase()));
  if (!pl || !Array.isArray(pl.items)) throw new Error("This playlist could not be read.");
  for (const [c, d] of Object.entries(pl.drills || {})) {
    if (!/^[a-f0-9]{16}$/.test(c) || !d || !d.item || !d.scene || d.item.shareCode !== c || downloads().has(c)) continue;
    saveDownload(c, { ...d.item, shared: true }, d.scene);
  }
  const missing = [];
  for (const it of pl.items) {
    const c = String(it?.code || "").toLowerCase();
    if (!/^[a-f0-9]{16}$/.test(c) || haveDrill(c)) continue;
    try { await downloadDrill(c); } catch { missing.push(c); }
  }
  return { code: pl.code, name: pl.name, author: pl.author, items: pl.items, missing };
});
ipcMain.handle("aim:workshop:scores", async (_event, code, options) => {
  if (!/^[a-f0-9]{16}$/i.test(String(code || ""))) throw new Error("Invalid drill.");
  code = String(code).toLowerCase();
  // board-recent-v1: one rolling board (the service's last-14-days window); limit 5..100.
  const limit = Math.max(5, Math.min(100, Number(options?.limit) || 5));
  const board = await workshopRequest("/v1/workshop/" + code + "/scores" + (limit === 5 ? "" : "?limit=" + limit), { authorized: !!savedWorkshopSession()?.token });
  return keepBoard(code, board);
});
// unrank-fix-v1 (16 Dec 2026): which drills are ranked, from the whole catalog (the page's card list holds only the
// newest 100, so the moderator menu offered "Add to Ranked" on older ranked drills and they could not be taken off).
ipcMain.handle("aim:workshop:rankedCodes", async () => {
  await approvedCommunityCards();
  return [...communityItems.values()].filter((item) => item.ranked).map((item) => item.shareCode);
});
// boards-index-v1: the Leaderboards page: every Workshop drill (catalog) + per-drill players/leaders/your ranks.
ipcMain.handle("aim:workshop:boards", async () => {
  await approvedCommunityCards();
  const drills = [...communityItems.values()].map((item) => ({
    code: item.shareCode, name: item.name, author: item.authorNickname || item.authorName || "", mapId: item.mapId || null,
    featured: !!item.featured, coach: !!item.coach, ranked: !!item.ranked, coverCode: Number.isSafeInteger(item.coverVersion) ? item.shareCode + "-" + item.coverVersion : null, duration: Number(item.facts?.duration) || null, bots: Number(item.facts?.bots) || null,
  }));
  let index = null;
  try { index = await workshopRequest("/v1/boards", { authorized: !!savedWorkshopSession()?.token }); } catch {}
  return { drills, boards: index?.boards || {}, mine: index?.mine || {}, days: index?.days || 14, online: !!index };
});
ipcMain.handle("aim:workshop:submitScore", async (_event, code, round, played) => {
  if (!/^[a-f0-9]{16}$/i.test(String(code || "")) || !round || typeof round !== "object") throw new Error("Invalid round.");
  code = String(code).toLowerCase();
  // run-replay-v1: a watched run is someone else's round played back; it never goes on the board.
  if (played?.engine === "native" && nativeRoundApi?.watching()) return { ok: false, notSent: true, watched: true, reason: "that was a replay" };
  // score-gate-v1: a round of a changed drill never goes on the leaderboard (what was served, plus the picks now).
  const changed = [...new Set([...(servedChanges.get(code) || []), ...drillChanges(code, null).filter((r) => r !== "enemy rank was changed")])];
  if (changed.length) return { ok: false, notSent: true, reason: changed[0] };
  // score-gate-v2: the downloaded copy that was played must still be the published drill.
  if (servedCopies.has(code)) {
    const published = communitySceneCache.get(code) || await workshopRead("/v1/scenes/" + code);
    if (!published) return { ok: false, notSent: true, reason: "the drill could not be checked against the Workshop" };
    communitySceneCache.set(code, published);
    if (stableJson(published) !== stableJson(servedCopies.get(code))) return { ok: false, notSent: true, reason: "your downloaded copy of this drill was changed" };
  }
  // drill-locks-v1: the native engine always plays the locked agent; the web engine plays the saved one.
  const lock = servedLocks.get(code);
  if (lock && played?.engine !== "native" && played?.agent !== lock) return { ok: false, notSent: true, reason: lock === "none" ? "this drill has no agent" : "this drill is locked to " + lock[0].toUpperCase() + lock.slice(1) };
  const pick = (value) => (typeof value === "number" && Number.isFinite(value) ? value : null);
  const body = { score: pick(round.score), seconds: pick(round.seconds), accuracy: pick(round.accuracy),
    killed: Number.isInteger(round.killed) ? round.killed : null, total: Number.isInteger(round.total) ? round.total : null };
  // Same rule and rounding as the service: more points, or the same points in less time.
  const known = scoreBoards.get(code), me = known?.board?.me;
  const score = typeof body.score === "number" ? Math.round(body.score) : null;
  const seconds = typeof body.seconds === "number" ? Math.round(body.seconds * 100) / 100 : null;
  if (me && known.account && known.account === savedWorkshopSession()?.user?.id &&
      score !== null && typeof me.score === "number" &&
      !(score > me.score || (score === me.score && seconds !== null && seconds < me.seconds))) {
    return { ...known.board, ok: true, best: false, kept: true }; // not a new best: nothing sent
  }
  const posted = await workshopRequest("/v1/workshop/" + code + "/scores", { method: "POST", authorized: true, body });
  // run-replay-v1: in the top 10 of a ranked board with no watchable run yet: send this round's recording.
  if (played?.engine === "native" && posted?.me && posted.me.rank <= 10 && !posted.me.run && communityItems.get(code)?.ranked !== false) {
    try { if (await uploadRun(code, posted.me.score)) posted.me.run = true; } catch (error) { console.warn("[runs] upload failed:", error.message); }
  }
  return keepBoard(code, posted);
});
async function uploadRun(code, boardScore) {
  const last = nativeRoundApi?.lastRun(code);
  if (!last) return false;
  const run = JSON.parse(fs.readFileSync(last.file, "utf8"));
  if (Math.round(Number(run?.result?.score)) !== boardScore) return false; // not the round that made the place
  // run-upload-no-paths-v1 (17 Dec 2026): the engine's local folders (recordDir, the map's collision file path)
  // name the player's Windows account and never leave this PC. Watching needs neither field.
  delete run.recordDir;
  if (typeof run.collision === "string") run.collision = path.basename(run.collision.replace(/\\/g, "/"));
  const post = async (value) => !!(await workshopRequest("/v1/workshop/" + code + "/run", { method: "POST", authorized: true,
    body: { run: require("zlib").gzipSync(Buffer.from(JSON.stringify(value), "utf8")).toString("base64") } }))?.kept;
  // run-look-v1: with the skins it was played with. A service that refuses the extra field still gets the plain run.
  if (last.look) try { if (await post({ ...run, look: last.look })) return true; } catch (error) { console.warn("[runs] upload with skins failed:", error.message); }
  return post(run);
}
// run-replay-v1: Watch #place on a ranked board. The run is saved where the engine can read it, and the next
// native round of this drill plays it (native-round.js); the page then starts the drill as Play does.
// run-look-v1: the first call only reads the run and lists its guns and skins. Once the page knows which of them are on
// this PC it calls again with wear = { skins, label }, which starts the run just read.
let readRun = null; // { code, place, file, run }
ipcMain.handle("aim:workshop:watchRun", async (_event, code, place, name, wear) => {
  if (!/^[a-f0-9]{16}$/i.test(String(code || "")) || !(Number.isInteger(place) && place >= 1 && place <= 10)) throw new Error("Invalid run.");
  if (!nativeRoundApi) throw new Error("Watch needs the native 3D engine.");
  code = String(code).toLowerCase();
  const start = (skins, label) => nativeRoundApi.watch({ code, file: readRun.file, agent: readRun.run.agent, place, name: String(name || "").slice(0, 60),
    label: String(label || "").slice(0, 60), skins, levels: skins ? runLook.clean(readRun.run.look)?.levels : null });
  if (wear && readRun?.code === code && readRun.place === place) { start(wear.skins, wear.label); return { ok: true }; }
  const data = await workshopRequest("/v1/workshop/" + code + "/run?place=" + place, {});
  const text = require("zlib").gunzipSync(Buffer.from(String(data?.gz || ""), "base64")).toString("utf8");
  const run = JSON.parse(text);
  fs.mkdirSync(nativeRoundApi.runDir, { recursive: true });
  const file = path.join(nativeRoundApi.runDir, "watch-" + code + "-" + place + ".json");
  fs.writeFileSync(file, text);
  readRun = { code, place, file, run: { agent: run.agent, look: run.look } };
  return { ok: true, score: data.score, agent: run.agent, look: runLook.used(run) };
});
// Moderator: set a drill's cover (base64 JPEG/PNG/WebP) or reset it (image null).
ipcMain.handle("aim:workshop:cover", async (_event, code, image, type) => {
  if (!/^[a-f0-9]{16}$/i.test(String(code || ""))) throw new Error("Invalid drill.");
  if (image !== null && (typeof image !== "string" || image.length > 290000 || !["image/jpeg", "image/png", "image/webp"].includes(type))) {
    throw new Error("Use a JPEG, PNG or WebP picture of at most 200 KB.");
  }
  try {
    return await workshopRequest("/v1/mod/" + String(code).toLowerCase() + "/cover",
      { method: "POST", authorized: true, body: image === null ? { image: null } : { image, type } });
  } catch (error) {
    if (/^not found\.?$/i.test(error.message || "")) throw new Error("The workshop server has not been updated for covers yet.");
    throw error;
  } finally {
    communityCache = { at: 0, promise: null };
  }
});
// creator-tools-v1: the drill's creator changes its picture (base64 or null to reset), renames or deletes it.
// The service checks that the signed-in account uploaded the drill.
ipcMain.handle("aim:workshop:own", async (_event, code, action, value) => {
  if (!/^[a-f0-9]{16}$/i.test(String(code || "")) || !["cover", "rename", "describe", "delete"].includes(action)) throw new Error("Invalid request.");
  let body = null;
  if (action === "cover") {
    if (value !== null && (typeof value?.image !== "string" || value.image.length > 290000 || value.type !== "image/jpeg")) {
      throw new Error("Use a JPEG, PNG or WebP picture of at most 200 KB.");
    }
    body = value === null ? { image: null } : { image: value.image, type: value.type };
  }
  if (action === "rename") {
    if (typeof value !== "string" || !value.trim() || value.length > 80) throw new Error("The drill name must be 1 to 80 characters.");
    body = { title: value };
  }
  if (action === "describe") { // description-v1: empty clears it
    if (typeof value !== "string" || value.length > 500) throw new Error("The description must be at most 500 characters.");
    body = { description: value };
  }
  try {
    return await workshopRequest("/v1/own/" + String(code).toLowerCase() + "/" + action, { method: "POST", authorized: true, body });
  } catch (error) {
    if (/^not found\.?$/i.test(error.message || "")) throw new Error("The workshop server has not been updated for creator tools yet. Deploy the new worker first.");
    throw error;
  } finally {
    communityCache = { at: 0, promise: null }; // the catalog just changed
  }
});
ipcMain.handle("aim:workshop:like", async (_event, code, on) => {
  if (!/^[a-f0-9]{16}$/i.test(String(code || "")) || typeof on !== "boolean") throw new Error("Invalid like request.");
  const result = await workshopRequest("/v1/workshop/" + String(code).toLowerCase() + "/like",
    { method: "POST", authorized: true, body: { on } });
  communityCache = { at: 0, promise: null }; // next catalog read shows the new count
  return result;
});
// studio-source-v1 (18 Dec 2026, user): Publish and Update also send the Studio's own drill, so the creator can open it
// in Studio again later (Workshop > Edit > Edit in Studio). Too big to send: left out. A server from before this
// (smaller upload limit) answers 413: sent again without it.
const STUDIO_SOURCE_BYTES = 300000;
function studioSource(entry) {
  const drill = { ...entry.drill };
  delete drill.code; // this PC's own file code
  delete drill.rebuilt; // recover-drills-v1: checked by its creator once it is published
  const source = { drill, type: entry.item.type || "basic" };
  return Buffer.byteLength(JSON.stringify(source)) <= STUDIO_SOURCE_BYTES - 200 ? source : null;
}
const withSource = (send, entry) => {
  const source = studioSource(entry);
  return send(source).catch((error) => { if (source && error.status === 413) return send(null); throw error; });
};
ipcMain.handle("aim:workshop:publish", async (_event, code, form) => {
  const entry = studio.all().find((item) => item.item.shareCode === code);
  if (!entry) throw new Error("Save the drill in Studio before publishing.");
  if (untouchedCopy(entry)) throw new Error("Change something in this copy before you publish it."); // copy-drills-v1
  const scene = typeof entry.scene.doc === "string" ? JSON.parse(entry.scene.doc) : entry.scene.doc;
  let description = typeof form?.description === "string" ? form.description.trim().slice(0, 500) : entry.item.description || "";
  // copy-drills-v1: a copy of someone's drill always names the original
  const credit = entry.drill?.basedOn?.name && basedOnText(entry.drill.basedOn);
  if (credit && !description.endsWith(credit)) {
    const own = description.replace(credit, " ").replace(/\s+/g, " ").trim().slice(0, 498 - credit.length).replace(/[\s.]+$/, "");
    description = own ? own + ". " + credit : credit;
  }
  return withSource((source) => workshopRequest("/v1/workshop", { method: "POST", authorized: true, body: {
    // publish-form-v1: the name and description typed in the Publish dialog, else the drill's own
    title: typeof form?.title === "string" && form.title.trim() ? form.title.trim().slice(0, 80) : entry.item.name,
    description, scene,
    ...(source ? { source } : {}),
  } }), entry);
});
// coach-tools-v1 (18 Dec 2026, user): coaches change Ranked and update their published drills in place.
const coachTools = (error) => {
  if (/^not found.?$/i.test(error.message || "")) throw new Error("The workshop server has not been updated for coach tools yet. Deploy the new worker first.");
  throw error;
};
ipcMain.handle("aim:workshop:coachRank", (_event, code, on) => {
  if (!/^[a-f0-9]{16}$/i.test(String(code || "")) || typeof on !== "boolean") throw new Error("Invalid request.");
  return workshopRequest(`/v1/coach/${String(code).toLowerCase()}/${on ? "rank" : "unrank"}`, { method: "POST", authorized: true })
    .catch(coachTools).finally(() => { communityCache = { at: 0, promise: null }; });
});
ipcMain.handle("aim:workshop:mine", () => workshopRequest("/v1/own/mine", { authorized: true }).catch(coachTools));
ipcMain.handle("aim:workshop:update", async (_event, code, target, form) => {
  if (!/^[a-f0-9]{16}$/i.test(String(target || ""))) throw new Error("Pick a published drill to update.");
  const entry = studio.all().find((item) => item.item.shareCode === code);
  if (!entry) throw new Error("Save the drill in Studio before updating.");
  const scene = typeof entry.scene.doc === "string" ? JSON.parse(entry.scene.doc) : entry.scene.doc;
  const done = await withSource((source) => workshopRequest(`/v1/own/${String(target).toLowerCase()}/update`, { method: "POST", authorized: true, body: {
    title: typeof form?.title === "string" && form.title.trim() ? form.title.trim().slice(0, 80) : null,
    description: typeof form?.description === "string" ? form.description.trim().slice(0, 500) : null, scene,
    ...(source ? { source } : {}),
  } }), entry).catch(coachTools).finally(() => { communityCache = { at: 0, promise: null }; });
  if (entry.drill?.rebuilt) { // recover-drills-v1: published now, so no reminder to check it any more
    const { rebuilt, ...drill } = entry.drill;
    try { studio.save({ drill, doc: scene, type: entry.item.type, keepTime: true }); } catch (error) { console.warn("Studio save:", error.message); }
  }
  return done;
});
// studio-source-v1: Edit in Studio. Gets the published drill's Studio copy and saves it as a NEW Studio drill (a copy
// already on this PC is never overwritten). workshopCode makes Publish pick "Update: <that drill>". Returns its code.
// edit-old-drills-v1 (19 Dec 2026, user): drills published before 1.6.1 have no Studio copy on the server. The published
// scene still names the Studio file it was made from (meta.id = "studio-<code>"), so the creator's own file on this PC is
// used instead. It may have been changed since it was published: local = true makes Studio say so.
//
// recover-drills-v1 (19 Dec 2026, user): that file may be deleted too. Order: a copy on this PC that plays the same as the
// published drill, the same from a backup, then any copy on this PC, any backup, and last a Studio drill rebuilt from
// the published one by the engine (not exact). local = "pc" | "backup" | "rebuilt" tells Studio what to say; same = it
// plays like the published drill.
const sceneDoc = (scene) => (typeof scene?.doc === "string" ? JSON.parse(scene.doc) : scene?.doc);
const addedWall = (block) => /^lockwall-/.test(block?.id || ""); // walls-overlay-v1: put on the published drill afterwards
// The scene without its name and locks, keys sorted, to compare two versions of a drill.
function playsLike(doc) {
  const sorted = (v) => (Array.isArray(v) ? v.map(sorted) : v && typeof v === "object"
    ? Object.fromEntries(Object.keys(v).sort().map((k) => [k, sorted(v[k])])) : v);
  const { meta, blocks, rules, ...rest } = doc;
  const { buyMenu, lockAgent, abilities, ...play } = rules || {};
  return JSON.stringify(sorted({ ...rest, rules: play, blocks: (blocks || []).filter((b) => !addedWall(b)) }));
}
// The published drill's locks, as the Studio writes them.
function takeLocks(drill, rules) {
  drill.round = { ...drill.round };
  delete drill.round.lockAgent; delete drill.round.lockGun;
  if (rules?.lockAgent !== undefined) drill.round.lockAgent = rules.lockAgent;
  if (rules?.buyMenu === false) drill.round.lockGun = true;
}
// Invisible walls and locks added to the published drill later are not in the creator's file: put them in the copy,
// or the next Update would take them off again.
function keepAddedWalls(drill, doc, published) {
  const walls = (published.blocks || []).filter(addedWall);
  if (!walls.length) return doc;
  const r3 = (v) => Math.round(v * 1000) / 1000;
  drill.items = [...drill.items, ...walls.map((b, i) => ({
    id: `air-added-${i + 1}`, kind: "wall", invisible: true, x: b.position.x, y: r3(b.position.y - b.size.y / 2), z: b.position.z,
    length: b.size.x, height: b.size.y, turn: r3((b.rotationY || 0) * 180 / Math.PI),
  }))];
  takeLocks(drill, published.rules);
  const rules = { ...doc.rules };
  for (const k of ["buyMenu", "lockAgent", "abilities"]) {
    if (published.rules?.[k] !== undefined) rules[k] = published.rules[k]; else delete rules[k];
  }
  return { ...doc, rules, blocks: [...doc.blocks, ...walls] };
}
// The engine reads the published scene back into a Studio drill (aimval-engine.exe --studio-import).
async function rebuildStudioDrill(published, doc, target) {
  const dir = fs.mkdtempSync(path.join(app.getPath("temp"), "openvaim-drill-"));
  const from = path.join(dir, "published.json"), to = path.join(dir, "studio.json");
  try {
    fs.writeFileSync(from, JSON.stringify({
      item: { name: String(published.name || "My drill"), description: "", shareCode: target, sceneKey: String(published.sceneKey || target),
        mapId: doc.environment?.map ?? null, type: "basic", sort: 0, status: 1, featured: false, playCount: 0,
        createTime: String(published.createTime || ""), updateTime: String(published.updateTime || "") },
      scene: { authorNickname: "", authorUid: "", blockCount: (doc.blocks || []).length, description: "", doc },
    }));
    await new Promise((resolve) => {
      const child = require("child_process").execFile(require("./native-round").EXE, ["--studio-import", from, to],
        { timeout: 30000, windowsHide: true }, (error) => { if (error) console.warn("Studio import:", error.message); resolve(); });
      child.on("error", () => {});
    });
    const result = JSON.parse(fs.readFileSync(to, "utf-8"));
    if (result.error) console.warn("Studio import:", result.error);
    if (!Array.isArray(result.drill?.items)) return null;
    const drill = result.drill;
    delete drill.code; delete drill.shareCode; delete drill.createTime;
    const { finish } = await import(require("url").pathToFileURL(path.join(__dirname, "studio-rebuild.mjs")).href);
    const { lost } = finish(drill, doc); // paint, arrows, hold dot, colors, round switches
    if (lost) console.warn("Studio import:", lost, "painted marks could not be read back");
    return drill;
  } catch (error) {
    console.warn("Studio import:", error.message);
    return null;
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
}
async function editFromThisPc(target) {
  const published = (await workshopRequest(`/v1/scenes/${target}`)).data;
  const doc = sceneDoc(published);
  if (!doc || doc.schemaVersion !== 2 || !doc.meta) throw new Error("The published drill could not be read.");
  const made = /^studio-([a-f0-9]{16})$/i.exec(doc.meta.id || "")?.[1].toLowerCase();
  const onPc = made && studio.all().find((item) => item.item.shareCode === made);
  const copies = [...(onPc ? [{ entry: onPc, local: "pc" }] : []),
    ...(made ? backups.studioDrills(made).map((b) => ({ ...b, local: "backup" })) : [])];
  const live = playsLike(doc);
  const same = copies.find((c) => { try { return playsLike(sceneDoc(c.entry.scene)) === live; } catch { return false; } });
  const pick = same || copies[0];
  let copy, scene;
  if (pick) {
    copy = { ...pick.entry.drill };
    scene = keepAddedWalls(copy, sceneDoc(pick.entry.scene), doc);
  } else {
    copy = await rebuildStudioDrill(published, doc, target);
    if (!copy) throw new Error("This drill has no Studio copy on this PC or in its backups, and it could not be rebuilt from the published version.");
    copy.rebuilt = true; // Publish reminds to check it
    scene = JSON.parse(JSON.stringify(doc)); // until it is saved in Studio it is still the published drill
  }
  delete copy.code;
  copy.workshopCode = target;
  if (typeof published.name === "string" && published.name.trim()) copy.name = published.name.trim().slice(0, 60);
  // A note too long for Studio is left empty: Publish then keeps the published description.
  const note = typeof published.description === "string" ? published.description : "";
  copy.note = note.length <= 300 ? note : "";
  const type = pick?.entry.item.type || published.type;
  return { code: studio.save({ drill: copy, doc: scene, type }).code, local: pick?.local || "rebuilt", same: !!same };
}
// copy-drills-v1 (19 Dec 2026, user): any player gets their own Studio copy of any Workshop drill, read back from the
// published drill. It never carries workshopCode, so Publish sends it as a new drill; only the creator (checked by the
// service) updates the original. basedOn credits the original when the copy is published.
// The service keeps this line when it ends the description (copy-credit-v1).
const basedOnText = (from) => { const t = (v) => String(v).replace(/[<>"]/g, "").replace(/\s+/g, " ").trim(); return `Based on "${t(from.name)}" by ${t(from.by)}`; };
// One copy at a time, the drill is asked for at most once in 5 minutes, and a copy that was not changed yet is opened
// again: clicking a lot costs the service nothing and does not fill Studio.
const COPY_CACHE_MS = 300000, copyReads = new Map();
let copying = false;
async function readForCopy(target) {
  const kept = copyReads.get(target);
  if (kept && Date.now() - kept.at < COPY_CACHE_MS) return kept.published;
  const published = (await workshopRequest(`/v1/scenes/${target}`)).data;
  copyReads.delete(target);
  copyReads.set(target, { at: Date.now(), published });
  if (copyReads.size > 20) copyReads.delete(copyReads.keys().next().value);
  return published;
}
// Studio writes basedOn.print with the first save of a copy.
const untouchedCopy = (entry) => !!entry.drill?.basedOn && !entry.drill.basedOn.print;
ipcMain.handle("aim:workshop:copyToStudio", async (_event, code) => {
  if (copying) throw new Error("A copy is already being opened.");
  copying = true;
  try { return await copyToStudio(code); } finally { copying = false; }
});
async function copyToStudio(code) {
  if (!/^[a-f0-9]{16}$/i.test(String(code || ""))) throw new Error("Invalid drill.");
  const target = String(code).toLowerCase();
  const published = await readForCopy(target);
  const doc = sceneDoc(published);
  if (!doc || doc.schemaVersion !== 2 || !doc.meta) throw new Error("The published drill could not be read.");
  const version = String(published.updateTime || "");
  const before = studio.all().find((e) => untouchedCopy(e) && e.drill.basedOn.code === target && e.drill.basedOn.version === version);
  if (before) return { code: before.item.shareCode, local: "copy" };
  const copy = await rebuildStudioDrill(published, doc, target);
  if (!copy) throw new Error("This drill can't be opened in Studio.");
  const name = String(published.name || "").trim() || "My drill";
  delete copy.workshopCode;
  copy.rebuilt = true;
  copy.basedOn = { code: target, version, name: name.slice(0, 80), by: String(published.authorNickname || "").trim().slice(0, 60) || "another player" };
  copy.name = name.slice(0, 53).trim() + " (copy)";
  copy.note = basedOnText(copy.basedOn);
  return { code: studio.save({ drill: copy, doc: JSON.parse(JSON.stringify(doc)), type: published.type }).code, local: "copy" };
}
ipcMain.handle("aim:workshop:editInStudio", async (_event, code) => {
  if (!/^[a-f0-9]{16}$/i.test(String(code || ""))) throw new Error("Invalid drill.");
  const target = String(code).toLowerCase();
  let result;
  try { result = await workshopRequest(`/v1/own/${target}/source`, { authorized: true }); }
  catch (error) {
    if (error.status === 404 && /^not found\.?$/i.test(error.message || "")) throw new Error("The workshop server has not been updated for Edit in Studio yet.");
    if (error.status === 404 && /^No Studio copy/i.test(error.message || "")) return editFromThisPc(target); // edit-old-drills-v1
    throw error;
  }
  const data = result?.data;
  const drill = data?.drill;
  if (!drill || typeof drill !== "object" || !Array.isArray(drill.items)) throw new Error("The Studio copy of this drill could not be read.");
  let doc;
  try { doc = typeof data.doc === "string" ? JSON.parse(data.doc) : data.doc; } catch { doc = null; }
  if (!doc || doc.schemaVersion !== 2 || !doc.meta) throw new Error("The published drill could not be read.");
  const copy = { ...drill, workshopCode: target };
  delete copy.code;
  if (typeof data.name === "string" && data.name.trim()) copy.name = data.name.trim().slice(0, 60); // a rename since then
  return { code: studio.save({ drill: copy, doc, type: data.type }).code };
});
ipcMain.handle("aim:workshop:pending", () => workshopRequest("/v1/mod/pending", { authorized: true }));
ipcMain.handle("aim:workshop:moderate", (_event, code, action) => {
  if (!/^[a-f0-9]{16}$/i.test(code) || !["approve", "reject", "hide", "unhide", "pin", "unpin", "delete", "ban", "coach", "uncoach", "rank", "unrank", "resetboard"].includes(action)) {
    throw new Error("Invalid moderation request.");
  }
  return workshopRequest(`/v1/mod/${code}/${action}`, { method: "POST", authorized: true })
    .catch((error) => {
      // A workshop service from before 12 Nov 2026 has no Pin or Delete yet.
      if (["pin", "unpin", "delete"].includes(action) && /^not found.?$/i.test(error.message || "")) {
        throw new Error("The workshop server has not been updated for Pin and Delete yet.");
      }
      if ((action === "coach" || action === "uncoach") && /^not found.?$/i.test(error.message || "")) {
        throw new Error("The workshop server has not been updated for coaches yet. Deploy the new worker first.");
      }
      if ((action === "rank" || action === "unrank") && /^not found.?$/i.test(error.message || "")) {
        throw new Error("The workshop server has not been updated for Leaderboards yet. Deploy the new worker first.");
      }
      if (action === "ban" && /^not found.?$/i.test(error.message || "")) {
        throw new Error("The workshop server has not been updated for Ban yet. Deploy the new worker first.");
      }
      throw error;
    })
    .then((result) => {
      if (reviewPreview && reviewPreview.item.shareCode === code.toLowerCase()) reviewPreview = null;
      return result;
    })
    .finally(() => { communityCache = { at: 0, promise: null }; }); // the catalog just changed
});
ipcMain.handle("aim:workshop:published", () => workshopRequest("/v1/mod/published", { authorized: true }));
// auto-approve-v1: the moderator's auto-approve switch (kept by the workshop service, checked there).
const oldServiceForAuto = (error) => {
  if (/^not found.?$/i.test(error.message || "")) throw new Error("The workshop server has not been updated for Auto-approve yet.");
  throw error;
};
ipcMain.handle("aim:workshop:settings", () => workshopRequest("/v1/mod/settings", { authorized: true }).catch(oldServiceForAuto));
ipcMain.handle("aim:workshop:setSettings", (_event, value) => workshopRequest("/v1/mod/settings", { method: "POST", authorized: true,
  body: { autoApprove: value?.autoApprove === true, approveWaiting: value?.approveWaiting === true } })
  .catch(oldServiceForAuto)
  .finally(() => { communityCache = { at: 0, promise: null }; }));
// unban-v1: banned accounts (moderator only, checked by the service) and unbanning one by its Discord ID.
const oldServiceForBan = (error) => {
  if (/^not found.?$/i.test(error.message || "")) throw new Error("The workshop server has not been updated for Unban yet. Deploy the new worker first.");
  throw error;
};
ipcMain.handle("aim:workshop:banned", () => workshopRequest("/v1/mod/banned", { authorized: true }).catch(oldServiceForBan));
ipcMain.handle("aim:workshop:unban", (_event, accountId) => {
  if (!/^\d{16,22}$/.test(String(accountId || ""))) throw new Error("Invalid account.");
  return workshopRequest(`/v1/mod/account/${accountId}/unban`, { method: "POST", authorized: true })
    .catch(oldServiceForBan)
    .finally(() => { communityCache = { at: 0, promise: null }; });
});
// board-shadow-v1 (18 Dec 2026, user): 4-day shadow ban from the leaderboards (moderator only, checked by the service).
ipcMain.handle("aim:workshop:boardShadow", (_event, accountId) => {
  if (!/^\d{16,22}$/.test(String(accountId || ""))) throw new Error("Invalid account.");
  return workshopRequest(`/v1/mod/account/${accountId}/boardshadow`, { method: "POST", authorized: true })
    .catch((error) => {
      if (/^(not found|method not allowed)\.?$/i.test(error.message || "")) throw new Error("The workshop server has not been updated for the 4-day ban yet. Deploy the new worker first.");
      throw error;
    });
});
// board-remove-v1 (18 Dec 2026, user): take a cheater off every leaderboard (moderator only, checked by the service).
ipcMain.handle("aim:workshop:boardRemove", (_event, accountId) => {
  if (!/^\d{16,22}$/.test(String(accountId || ""))) throw new Error("Invalid account.");
  return workshopRequest(`/v1/mod/account/${accountId}/boardremove`, { method: "POST", authorized: true })
    .catch((error) => {
      if (/^not found.?$/i.test(error.message || "")) throw new Error("The workshop server has not been updated for Remove yet. Deploy the new worker first.");
      throw error;
    });
});
// Fetch an upload in any review state (moderator only, checked by the service) and list it
// in VALORANT Training so it can be played before a decision.
ipcMain.handle("aim:workshop:preview", async (_event, code) => {
  if (!/^[a-f0-9]{16}$/i.test(code)) throw new Error("Invalid upload.");
  const result = await workshopRequest(`/v1/mod/${code}/scene`, { authorized: true });
  const item = result.data && result.data.item, scene = result.data && result.data.scene;
  if (!item || !scene || item.shareCode !== code.toLowerCase() || typeof scene.doc !== "string") {
    throw new Error("The workshop service did not return this upload.");
  }
  reviewPreview = { item: { ...item, name: ("REVIEW: " + item.name).slice(0, 80), sort: 90 }, scene };
  return { code: item.shareCode };
});

app.whenReady().then(async () => {
  backups.onStartup();
  Menu.setApplicationMenu(null);
  session.defaultSession.webRequest.onBeforeRequest((details, callback) => {
    let protocol = "";
    try {
      protocol = new URL(details.url).protocol;
    } catch {}
    const allowed = ALWAYS_ALLOWED.has(protocol) || isLocal(details.url) || AIMVAL_CLIPS.test(details.url);
    if (!allowed) console.log(`BLOCKED: ${details.url.slice(0, 120)}`);
    callback({ cancel: !allowed });
  });
  try {
    meta = JSON.parse(fs.readFileSync(META_FILE, "utf-8"));
  } catch {
    meta = {};
  }
  if (!isDir(OUT)) {
    dialog.showErrorBox("openVaim", `The game files are missing:\n${OUT}`);
    app.quit();
    return;
  }
  // game-files-v1: the setup leaves out the big files (maps, skins, native packs); fetch any that are missing.
  let gameFilesWindow = { close() {} }, contentFetch = globalThis.fetch;
  if (app.isPackaged || process.env.AIM_CONTENT_TEST) {
    const testServer = /^http:\/\/127\.0\.0\.1:\d{2,5}$/.test(process.env.OPENVAIM_UPDATE_TEST_SERVER || "") ? process.env.OPENVAIM_UPDATE_TEST_SERVER : null;
    if (testServer) contentFetch = (url, init) => globalThis.fetch(String(url).replace("https://github.com", testServer), init);
    if (app.isPackaged && process.platform !== "darwin") gameFilesWindow = await require("./game-files").ensure({ app, BrowserWindow, ipcMain, fetchImpl: contentFetch }); // the Mac: mac-setup.js did this
  }
  const skinProgress = require("./skin-progress.js").create(BrowserWindow);
  try {
    prepareLobbyScripts(await require("./custom-skins.js").prepare(app, skinProgress.update, skinProgress.signal));
  } finally {
    skinProgress.finish();
  }
  try {
    await startServer();
  } catch (err) {
    const msg = err && err.code === "EADDRINUSE"
      ? `Port ${PORT} is already in use by another program.\n\nClose it (for example a running aim_offline.py) and start AimTrainer again, or start it on another port with --port=<number> (for example --port=8001). Settings and training history are saved per port, and Discord sign-in for the Community Workshop only works on the usual port.`
      : err && err.code === "EACCES"
      // odd-pcs-v1: Hyper-V, WSL and Docker make Windows reserve port ranges that can include ours.
      ? `Windows does not let openVaim use port ${PORT}. This usually happens when Hyper-V, WSL, Docker or a VPN has reserved it.\n\nRestart your PC and start openVaim again. If it still happens, open Command Prompt as administrator and run these two lines, then start openVaim:\nnet stop winnat\nnet start winnat`
      : `Could not start the local game server on port ${PORT}:\n${err && err.message}`;
    dialog.showErrorBox("openVaim", msg);
    app.quit();
    return;
  }
  registerSkinLibrary();
  // on-demand-content-v1: skins and maps the player downloads from Collection and the drill list.
  const content = require("./content-store").register({ app, ipcMain, getWindow: () => mainWindow, fetchImpl: contentFetch,
    trusted: (event) => !!mainWindow && !mainWindow.isDestroyed() && event.sender === mainWindow.webContents && event.senderFrame === event.sender.mainFrame && new URL(event.senderFrame.url).origin === ORIGIN,
    inRound: () => !!nativeRoundApi?.inRound(), engineFilesChanged: (kind) => { if (kind === "skin") nativeRoundApi?.skinsChanged(); } });
  mainWindow = createWindow(ORIGIN + START_PATH);
  coachLink.startWith(mainWindow);
  skinProgress.close();
  gameFilesWindow.close();
  content.repair();
  // In-app updater (from 1.3.0): checks GitHub releases in the installed app only.
  require(process.platform === "darwin" ? "./mac-update" : "./release-updates").register(() => mainWindow);
  if (process.platform === "win32") require("./aimval-install").register(() => mainWindow); // aimval-install-v1
  // native-round-v1 (bridge step 4): Video > 3D engine Native plays rounds in aimval-engine.exe (native-round.js).
  nativeRoundApi = require("./native-round").register({
    app, ipcMain, getWindow: () => mainWindow, appId: "local.aimtrainer.offline",
    shuffleFor: (code) => servedShuffles.get(code),
    itemFor: (code) => trainingSet.items.find((i) => i.shareCode === code)
      || [...studio.all(), ...downloadedList()].find((e) => e && e.item && e.item.shareCode === code)?.item,
  });
  mainWindow.on("closed", () => app.quit());
  discordStatus.setEnabled(discordStatusOn());
});

app.on("window-all-closed", () => app.quit());
