// Path rules that sort every upstream (unkwsr/open-aim) file into a sync bucket.
// First match wins. Keep the most specific rules at the top.
//
// bucket   what kind of change it is
// action   what the sync agent does with it
//   import    content our importer reads as is; re-run the importer and its checks
//   port      upstream logic changed; port the behavior into our C++ and update parity.json
//   review    read it, usually no work (docs, CI, release notes)
//   ignore    never relevant to AimVal
// area     the parity area in docs/parity/parity.json that owns it

export const RULES = [
  // Drills and drill sets
  { glob: 'scenarios/**/*.json', bucket: 'drill', action: 'import', area: 'drills' },
  { glob: 'scenarios/**', bucket: 'docs', action: 'review', area: 'drills' },
  { glob: 'examples/**', bucket: 'drill', action: 'import', area: 'drills' },
  { glob: 'scripts/build-scenarios.mjs', bucket: 'drill-tooling', action: 'port', area: 'drills' },

  // Maps: glb, collision, lightmaps, PVS, minimap, surfaces
  { glob: 'app/site/aim-maps/**', bucket: 'map', action: 'import', area: 'maps' },
  { glob: 'base/aim-maps/**', bucket: 'map', action: 'import', area: 'maps' },
  { glob: 'app/site/aim-occlusion/**', bucket: 'map', action: 'import', area: 'maps' },
  { glob: 'tools/map-import/**', bucket: 'map-tooling', action: 'port', area: 'maps' },

  // Weapons, skins, viewmodels, ADS graphs, sprays, tracers, impacts
  { glob: 'app/site/aim-viewmodel/**', bucket: 'skin', action: 'import', area: 'weapons' },
  { glob: 'base/aim-viewmodel/**', bucket: 'skin', action: 'import', area: 'weapons' },
  { glob: 'base/aim-weapons/**', bucket: 'skin', action: 'import', area: 'weapons' },
  { glob: 'app/site/aim-ads/*.json', bucket: 'ads-graph', action: 'import', area: 'weapons' },
  { glob: 'app/site/aim-ads/*.bin', bucket: 'ads-graph', action: 'import', area: 'weapons' },
  { glob: 'app/site/aim-ads/**/*.mjs', bucket: 'ads-runtime', action: 'port', area: 'weapons' },
  { glob: 'app/site/aim-ads/**', bucket: 'ads-graph', action: 'import', area: 'weapons' },
  { glob: 'app/site/aim-sprays/**', bucket: 'fx', action: 'import', area: 'fx' },
  { glob: 'app/site/aim-tracers/**', bucket: 'fx', action: 'import', area: 'fx' },
  { glob: 'app/site/aim-impact/**', bucket: 'fx', action: 'import', area: 'fx' },
  { glob: 'base/aim-impact/**', bucket: 'fx', action: 'import', area: 'fx' },
  { glob: 'tools/flashfx/**', bucket: 'fx-tooling', action: 'port', area: 'fx' },

  // Agents and abilities
  { glob: 'base/aim-agents/**', bucket: 'agent', action: 'import', area: 'agents' },
  { glob: 'tools/import-bladestorm-motion.cjs', bucket: 'agent-tooling', action: 'port', area: 'agents' },
  { glob: 'tools/patch-bladestorm-motion.cjs', bucket: 'agent-logic', action: 'port', area: 'agents' },

  // Audio (game scripts under aim-audio are logic, the rest is sound data)
  { glob: 'app/site/aim-audio/*.mjs', bucket: 'audio-logic', action: 'port', area: 'audio' },
  { glob: 'app/site/aim-audio/**', bucket: 'audio', action: 'import', area: 'audio' },
  { glob: 'app/site/media/**', bucket: 'audio', action: 'import', area: 'audio' },
  { glob: 'app/fan-audio.js', bucket: 'audio-logic', action: 'port', area: 'audio' },
  { glob: 'app/hit-sound.js', bucket: 'audio-logic', action: 'port', area: 'audio' },

  // UI art and translations. These two modules own logic, not art.
  { glob: 'app/site/aim-ui/bot-visibility.mjs', bucket: 'bot-logic', action: 'port', area: 'bots' },
  { glob: 'app/site/aim-ui/frame-metrics.mjs', bucket: 'render-logic', action: 'port', area: 'render' },
  { glob: 'app/site/aim-ui/**', bucket: 'ui-asset', action: 'import', area: 'ui' },
  { glob: 'base/i18n/**', bucket: 'i18n', action: 'import', area: 'i18n' },
  { glob: 'app/translations*.js', bucket: 'i18n', action: 'port', area: 'i18n' },
  { glob: 'app/english-fixes.js', bucket: 'i18n', action: 'port', area: 'i18n' },
  { glob: 'app/**/i18n/**', bucket: 'i18n', action: 'import', area: 'i18n' },

  // The minified game itself (ishoutu build plus upstream rebuilds). Logic lives here.
  { glob: 'app/site/next/**/*.js', bucket: 'game-bundle', action: 'port', area: 'game-core' },
  { glob: 'app/site/_assets/**/next/**/*.js', bucket: 'game-bundle-copy', action: 'review', area: 'game-core' },
  { glob: 'app/site/next/**/*.css', bucket: 'game-style', action: 'port', area: 'ui' },
  { glob: 'app/site/next/**', bucket: 'game-bundle-meta', action: 'review', area: 'game-core' },
  { glob: 'app/site/assets/**/*.js', bucket: 'game-bundle', action: 'port', area: 'game-core' },
  { glob: 'app/site/assets/**', bucket: 'game-local', action: 'review', area: 'game-core' },
  { glob: 'app/site/_assets/**', bucket: 'game-bundle-copy', action: 'review', area: 'game-core' },
  // Readable local modules that own one parity area. First match wins, so keep them before the folder rule.
  { glob: 'app/site/local/wave-hud.mjs', bucket: 'game-local', action: 'port', area: 'drills' },
  { glob: 'app/site/local/round-timeline*.mjs', bucket: 'game-local', action: 'port', area: 'drills' },
  { glob: 'app/site/local/*-kit.mjs', bucket: 'agent-logic', action: 'port', area: 'agents' },
  { glob: 'app/site/local/*-hud.mjs', bucket: 'agent-logic', action: 'port', area: 'agents' },
  { glob: 'app/site/local/jett-*.mjs', bucket: 'agent-logic', action: 'port', area: 'agents' },
  { glob: 'app/site/local/neon-*.mjs', bucket: 'agent-logic', action: 'port', area: 'agents' },
  { glob: 'app/site/local/chamber-*.mjs', bucket: 'agent-logic', action: 'port', area: 'agents' },
  { glob: 'app/site/local/weapon-loadout.mjs', bucket: 'agent-logic', action: 'port', area: 'agents' },
  { glob: 'app/site/local/map-frustum-cache.mjs', bucket: 'render-logic', action: 'port', area: 'render' },
  { glob: 'app/site/local/map-instance-visibility.mjs', bucket: 'render-logic', action: 'port', area: 'render' },
  { glob: 'app/site/local/map-section-visibility.mjs', bucket: 'render-logic', action: 'port', area: 'render' },
  { glob: 'app/site/local/map-performance-detail.mjs', bucket: 'render-logic', action: 'port', area: 'render' },
  { glob: 'app/site/local/*map*.mjs', bucket: 'map-logic', action: 'port', area: 'maps' },
  { glob: 'app/site/local/rope-attachment.mjs', bucket: 'map-logic', action: 'port', area: 'maps' },
  { glob: 'app/site/local/potato.mjs', bucket: 'render-logic', action: 'port', area: 'render' },
  { glob: 'app/site/local/training-range-art.mjs', bucket: 'render-logic', action: 'port', area: 'render' },
  { glob: 'app/site/local/*audio*.mjs', bucket: 'audio-logic', action: 'port', area: 'audio' },
  { glob: 'app/site/local/equipment-preparation-queue.mjs', bucket: 'weapon-logic', action: 'port', area: 'weapons' },
  { glob: 'app/site/local/firing-resource-preparation.mjs', bucket: 'weapon-logic', action: 'port', area: 'weapons' },
  { glob: 'app/site/local/loadout-warm-plan.mjs', bucket: 'weapon-logic', action: 'port', area: 'weapons' },
  { glob: 'app/site/local/target-workshop-backdrop.mjs', bucket: 'game-local', action: 'port', area: 'game-core' },
  { glob: 'app/site/local/workshop-*.mjs', bucket: 'workshop-logic', action: 'port', area: 'workshop' },
  { glob: 'app/site/local/**', bucket: 'game-local', action: 'port', area: 'game-core' },
  { glob: 'app/site/local-api/**', bucket: 'local-api', action: 'port', area: 'services' },
  { glob: 'app/site/aim-legacy/**', bucket: 'game-local', action: 'review', area: 'game-core' },
  { glob: 'base/next/**', bucket: 'game-bundle-base', action: 'review', area: 'game-core' },
  { glob: 'base/_assets/**', bucket: 'game-bundle-base', action: 'review', area: 'game-core' },
  { glob: 'base/aim/**', bucket: 'game-bundle-base', action: 'review', area: 'game-core' },
  { glob: 'base/basis/**', bucket: 'vendor', action: 'ignore', area: 'assets' },
  { glob: 'base/**', bucket: 'base-asset', action: 'review', area: 'assets' },
  { glob: 'site_meta.json', bucket: 'server-meta', action: 'ignore', area: 'services' },

  // Readable patches upstream applies to the minified bundle. These explain logic changes.
  { glob: 'tools/patch-scope-zoom2.cjs', bucket: 'bundle-patch', action: 'port', area: 'weapons' },
  { glob: 'tools/patch-*.cjs', bucket: 'bundle-patch', action: 'port', area: 'game-core' },
  { glob: 'tools/perf_patch.py', bucket: 'bundle-patch', action: 'review', area: 'render' },
  { glob: 'tools/set-round-times.cjs', bucket: 'bundle-patch', action: 'port', area: 'drills' },
  { glob: 'tools/import-*.cjs', bucket: 'asset-tooling', action: 'review', area: 'assets' },
  { glob: 'tools/export-studio-drills.mjs', bucket: 'drill-tooling', action: 'port', area: 'creator' },
  { glob: 'tools/**', bucket: 'tooling', action: 'review', area: 'tooling' },

  // Creator (Studio)
  { glob: 'app/studio/vendor/**', bucket: 'vendor', action: 'ignore', area: 'creator' },
  { glob: 'app/studio/**', bucket: 'creator', action: 'port', area: 'creator' },
  { glob: 'app/studio-*.js', bucket: 'creator', action: 'port', area: 'creator' },

  // Electron shell: windowing, server, IPC, packaging. We replace it, so only behavior matters.
  { glob: 'app/main.js', bucket: 'shell', action: 'port', area: 'shell' },
  { glob: 'app/preload.js', bucket: 'shell', action: 'review', area: 'shell' },
  { glob: 'app/package*.json', bucket: 'shell', action: 'review', area: 'shell' },
  { glob: 'app/build/**', bucket: 'packaging', action: 'ignore', area: 'shell' },
  { glob: 'app/*.cjs', bucket: 'shell', action: 'review', area: 'shell' },
  { glob: 'app/backups.js', bucket: 'player-data', action: 'port', area: 'player-data' },
  { glob: 'app/valorant-import*', bucket: 'settings-import', action: 'port', area: 'settings' },
  { glob: 'app/video-settings.js', bucket: 'settings', action: 'port', area: 'settings' },
  { glob: 'app/scope-zoom-setting.js', bucket: 'weapon-logic', action: 'port', area: 'weapons' },
  { glob: 'app/release-updates*', bucket: 'updater', action: 'review', area: 'shell' },
  { glob: 'app/community-*.js', bucket: 'workshop', action: 'port', area: 'workshop' },

  // Readable lobby modules that own one parity area. First match wins.
  { glob: 'app/enemy-rank*.js', bucket: 'drill-logic', action: 'port', area: 'drills' },
  { glob: 'app/drill-shuffle.js', bucket: 'drill-logic', action: 'port', area: 'drills' },
  { glob: 'app/shooting-error.js', bucket: 'game-logic', action: 'port', area: 'game-core' },
  { glob: 'app/angle-aids.js', bucket: 'game-logic', action: 'port', area: 'game-core' },
  { glob: 'app/target-workshop.js', bucket: 'game-logic', action: 'port', area: 'game-core' },
  { glob: 'app/advanced-tracers.js', bucket: 'fx-logic', action: 'port', area: 'fx' },
  { glob: 'app/frame-meter.js', bucket: 'render-logic', action: 'port', area: 'render' },
  { glob: 'app/frame-log.js', bucket: 'render-logic', action: 'port', area: 'render' },
  { glob: 'app/sniper-scopes.js', bucket: 'weapon-logic', action: 'port', area: 'weapons' },
  { glob: 'app/agent-picker.js', bucket: 'agent-logic', action: 'port', area: 'agents' },
  { glob: 'app/collection.js', bucket: 'ui-script', action: 'port', area: 'ui' },
  { glob: 'app/local-customization.js', bucket: 'ui-script', action: 'port', area: 'ui' },
  { glob: 'app/lobby-bar.js', bucket: 'ui-script', action: 'port', area: 'ui' },
  { glob: 'app/startup-screen.js', bucket: 'ui-script', action: 'port', area: 'ui' },
  { glob: 'app/interface-mode.js', bucket: 'settings', action: 'port', area: 'settings' },

  // Lobby and in-round UI scripts and styles injected into every page
  { glob: 'app/*.css', bucket: 'ui-style', action: 'port', area: 'ui' },
  { glob: 'app/*.js', bucket: 'ui-script', action: 'port', area: 'ui' },
  { glob: 'app/*.mjs', bucket: 'test', action: 'review', area: 'tooling' },

  // Docs, CI, repo meta
  { glob: 'CHANGELOG.md', bucket: 'changelog', action: 'review', area: 'meta' },
  { glob: 'docs/images/**', bucket: 'docs', action: 'ignore', area: 'meta' },
  { glob: 'docs/**', bucket: 'docs', action: 'review', area: 'meta' },
  { glob: '.github/**', bucket: 'ci', action: 'ignore', area: 'meta' },
  { glob: 'scripts/**', bucket: 'tooling', action: 'review', area: 'tooling' },
  { glob: '*', bucket: 'meta', action: 'review', area: 'meta' },
  { glob: '**', bucket: 'unclassified', action: 'review', area: 'meta' },
];

function globToRegExp(glob) {
  let re = '';
  for (let i = 0; i < glob.length; i++) {
    const c = glob[i];
    if (c === '*') {
      if (glob[i + 1] === '*') {
        // '**/' matches zero or more directories, '**' at the end matches anything
        if (glob[i + 2] === '/') { re += '(?:.*/)?'; i += 2; } else { re += '.*'; i += 1; }
      } else {
        re += '[^/]*';
      }
    } else if ('.+?^${}()|[]\\'.includes(c)) {
      re += '\\' + c;
    } else {
      re += c;
    }
  }
  return new RegExp('^' + re + '$');
}

const COMPILED = RULES.map((r) => ({ ...r, re: globToRegExp(r.glob) }));

export function classify(path) {
  const p = path.replace(/\\/g, '/');
  for (const r of COMPILED) {
    if (r.re.test(p)) return { bucket: r.bucket, action: r.action, area: r.area, rule: r.glob };
  }
  return { bucket: 'unclassified', action: 'review', area: 'meta', rule: null };
}
