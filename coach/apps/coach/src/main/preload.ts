/** Viewer window preload: exposes window.coachViewer (ViewerHost). The page parses every result. */
import { contextBridge, ipcRenderer } from "electron";

contextBridge.exposeInMainWorld("coachViewer", {
  load: () => ipcRenderer.invoke("viewer:load"),
  markReviewed: (req: unknown) => ipcRenderer.invoke("viewer:markReviewed", req),
});
