/**
 * Viewer window entry (esbuild IIFE → dist/viewer.js). Coach's preload exposes
 * `window.coachViewer` (ViewerHost); everything it returns is parsed here.
 */
import { mountViewer } from "./app.js";
import { ViewerPayload, type ViewerHost } from "./payload.js";

declare global {
  interface Window {
    coachViewer?: ViewerHost;
  }
}

async function main(): Promise<void> {
  const host = window.coachViewer;
  const root = document.body;
  if (!host) {
    root.textContent = "Viewer host not available.";
    return;
  }
  try {
    const payload = ViewerPayload.parse(await host.load());
    mountViewer(root, payload, host);
  } catch (e) {
    root.textContent = `Could not open the clip: ${e instanceof Error ? e.message : String(e)}`;
  }
}

void main();
