// Exits 1 when a game appears to be running, so window tests and launches can be skipped.
import { execFileSync } from "node:child_process";
import path from "node:path";

const names = new Set(["valorant-win64-shipping.exe", "valorant.exe", "cs2.exe", "javaw.exe"]);
const libraries = ["\steamapps\common\\", "\riot games\valorant\\", "\epic games\\"];
const ps = 'Get-Process | ForEach-Object { $p = if ($_.Path) { $_.Path } else { $_.ProcessName + ".exe" }; "$($_.Id)`t$p`t$($_.MainWindowTitle)" }';
let out = "";
try {
  out = execFileSync("powershell.exe", ["-NoProfile", "-NonInteractive", "-Command", ps], { encoding: "utf8", timeout: 20000 });
} catch (error) {
  console.error("game-guard could not list processes: " + error.message);
  process.exit(2);
}
const found = [];
for (const line of out.split(/\r?\n/)) {
  const [pid, file, title = ""] = line.split("\t");
  if (!file) continue;
  const lower = file.toLowerCase();
  const exe = path.win32.basename(lower);
  if (exe === "epicgameslauncher.exe") continue;
  const minecraft = exe === "javaw.exe" && /minecraft/i.test(title);
  if ((names.has(exe) && exe !== "javaw.exe") || minecraft || libraries.some((l) => lower.includes(l))) {
    found.push(`${path.win32.basename(file)} (pid ${pid})`);
  }
}
if (found.length && process.env.AIMVAL_IGNORE_GAME === "1") {
  console.log("Ignoring running game (AIMVAL_IGNORE_GAME=1): " + [...new Set(found)].join(", "));
  process.exit(0);
}
if (found.length) {
  console.log("GAME RUNNING: " + [...new Set(found)].join(", ") + ". Do not launch or close windows.");
  process.exit(1);
}
console.log("No game detected.");
