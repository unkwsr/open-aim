// focus-guard-v1 (4 Dec 2026, user: "make it so it doesn't lose focus"). When the game window loses focus during a
// round (mouse locked to the game) and you did not press Alt, Windows or Ctrl just before, another program took it.
// Windows then shows the game through its compositor ("Composed: Flip"), which can make motion uneven at full FPS.
// The guard takes the focus straight back. Your own Alt+Tab / Windows key / Ctrl+Shift+Esc are never fought, and it
// gives up after 3 take-backs in 10 s.
// Log: console "FOCUS GUARD: ..."; in Watch mode also <AIM_WATCH_DIR>/focus.jsonl with the program that took focus
// (tools/presentmon/analyze-display.mjs puts these lines in its time line).
"use strict";
const fs = require("node:fs"), path = require("node:path");
const { ipcMain } = require("electron");

const KEY_GRACE_MS = 1500, UNLOCK_GRACE_MS = 400, MAX_TAKES = 3, TAKE_WINDOW_MS = 10000;
let locked = false, unlockedAt = 0, modKeyAt = 0, takes = [];

const watchDir = process.env.AIM_WATCH_DIR || "";
const log = (o) => {
  const entry = { at: Date.now(), ...o };
  console.log("FOCUS GUARD: " + JSON.stringify(o));
  if (watchDir) try { fs.appendFileSync(path.join(watchDir, "focus.jsonl"), JSON.stringify(entry) + "\n"); } catch {}
};

// Watch mode only: one PowerShell kept ready, so the foreground program can be named within a few ms.
let who = null;
function startWho() {
  if (!watchDir || process.platform !== "win32") return;
  try {
    const { spawn } = require("node:child_process");
    const script = [
      'Add-Type @"',
      "using System; using System.Runtime.InteropServices; using System.Text;",
      "public static class FG { [DllImport(\"user32.dll\")] public static extern IntPtr GetForegroundWindow();",
      " [DllImport(\"user32.dll\")] public static extern int GetWindowThreadProcessId(IntPtr h, out int pid);",
      " [DllImport(\"user32.dll\", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n); }",
      '"@',
      "while ($true) { $l = [Console]::In.ReadLine(); if ($l -eq $null) { break }",
      " $h = [FG]::GetForegroundWindow(); $p = 0; [void][FG]::GetWindowThreadProcessId($h, [ref]$p); $sb = New-Object Text.StringBuilder 256; [void][FG]::GetWindowText($h, $sb, 256)",
      " $n = ''; try { $n = (Get-Process -Id $p -ErrorAction Stop).ProcessName } catch {}",
      " [Console]::Out.WriteLine(($l + \"`t\" + $n + \"`t\" + $p + \"`t\" + $sb.ToString())); [Console]::Out.Flush() }",
    ].join("\n");
    // The script goes in as -EncodedCommand so stdin carries only the queries.
    const child = spawn("powershell.exe", ["-NoProfile", "-NonInteractive", "-EncodedCommand", Buffer.from(script, "utf16le").toString("base64")],
      { stdio: ["pipe", "pipe", "ignore"], windowsHide: true });
    const waiting = new Map();
    let buf = "", seq = 0;
    child.stdout.on("data", (d) => {
      buf += d;
      let i;
      while ((i = buf.indexOf("\n")) >= 0) {
        const line = buf.slice(0, i).trim(); buf = buf.slice(i + 1);
        const [id, name, pid, title] = line.split("\t");
        const done = waiting.get(id);
        if (done) { waiting.delete(id); done({ process: name || "?", pid: Number(pid) || 0, title: (title || "").slice(0, 120) }); }
      }
    });
    child.on("error", () => { who = null; });
    child.on("exit", () => { who = null; });
    who = () => new Promise((resolve) => {
      const id = "q" + (++seq);
      waiting.set(id, resolve);
      setTimeout(() => { if (waiting.delete(id)) resolve(null); }, 1500);
      try { child.stdin.write(id + "\n"); } catch { waiting.delete(id); resolve(null); }
    });
    const stop = () => { try { child.kill(); } catch {} };
    process.on("exit", stop);
  } catch {}
}

function attach(win) {
  if (!win || win.isDestroyed()) return;
  startWho();
  ipcMain.on("aim:focus-guard", (event, msg) => {
    if (event.sender !== win.webContents || !msg) return;
    if (msg.t === "lock") { if (locked && !msg.on) unlockedAt = Date.now(); locked = !!msg.on; }
    else if (msg.t === "mod") modKeyAt = Date.now();
  });
  win.on("blur", () => {
    const now = Date.now();
    const inRound = locked || now - unlockedAt < UNLOCK_GRACE_MS;
    if (!inRound || win.isDestroyed() || win.isMinimized() || !win.isVisible()) return;
    if (now - modKeyAt < KEY_GRACE_MS) { log({ event: "you-left", note: "Alt/Windows/Ctrl pressed, focus left alone" }); return; }
    takes = takes.filter((t) => now - t < TAKE_WINDOW_MS);
    const take = takes.length < MAX_TAKES;
    const report = (by) => log({ event: take ? "stolen-taking-back" : "stolen-gave-up", by });
    if (who) who().then(report); else report(null);
    if (!take) return;
    takes.push(now);
    setTimeout(() => {
      if (win.isDestroyed()) return;
      // Raise above the other program for a moment, then take keyboard focus.
      win.setAlwaysOnTop(true, "screen-saver");
      win.moveTop();
      win.focus();
      win.webContents.focus();
      setTimeout(() => {
        if (win.isDestroyed()) return;
        win.setAlwaysOnTop(false);
        log({ event: "take-back-result", focused: win.isFocused() });
      }, 250);
    }, 30);
  });
}

module.exports = { attach };
