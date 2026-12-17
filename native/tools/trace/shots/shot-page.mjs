import { __aimShotCreateGame } from "/_assets/r20261021-1/next/js/OkAdunfX.js";

const width = 1920;
const height = 1080;

export async function runShot(run) {
  const config = {
    phase: "idle",
    duration: 3600,
    sensitivity: 0.4,
    renderScale: 1,
    renderResolution: { width, height },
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
  const settings = Object.fromEntries(
    Object.entries(config).map(([key, current]) => [key, { current }]));
  const game = __aimShotCreateGame(document.querySelector("main"), settings, {});
  try {
    const [diagnostic] = window.__aimWorkerGames;
    await diagnostic.ready;
    return await diagnostic.shot(run.doc, run.poses, run.receiver);
  } finally {
    game.dispose();
  }
}
