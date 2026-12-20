import { __aimTraceCreateGame } from "/_assets/r20261021-1/next/js/OkAdunfX.js";

export async function runTrace({ doc, tape, seed, sensitivity }) {
  const config = {
    phase: "idle",
    duration: doc.rules.duration,
    sensitivity,
    renderScale: 0.5,
    renderResolution: null,
    aspectRatio: 16 / 9,
    renderEveryNthFrame: 1,
    frameMode: "display",
    maxFps: 0,
    lowLatency: false,
    shadows: false,
    viewModel: false,
    viewModelFov: 90,
    viewModelHand: "right",
    viewModelGun: "default",
    adsMode: "hold",
    defaultToWalk: false,
    invertMouseY: false,
    tracers: false,
    flashLook: { id: "off" },
    bulletHoles: { enabled: false },
    audio: {},
  };
  const settings = Object.fromEntries(Object.entries(config).map(([key, current]) => [key, { current }]));
  const game = __aimTraceCreateGame(document.querySelector("main"), settings, {});
  try {
    const [diagnostic] = window.__aimWorkerGames;
    await diagnostic.ready;
    return await diagnostic.trace(doc, tape, seed);
  } finally {
    game.dispose();
  }
}
