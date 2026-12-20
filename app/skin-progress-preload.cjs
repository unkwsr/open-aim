"use strict";
const { ipcRenderer } = require("electron");
window.addEventListener("DOMContentLoaded", () => {
  document.querySelector("button").addEventListener("click", () => ipcRenderer.send("skin-update:skip"));
  ipcRenderer.on("skin-update:progress", (_, status, percent) => {
    document.querySelector("p").textContent = status;
    document.querySelector("i").style.width = percent + "%";
  });
});
