const { execFileSync } = require("node:child_process");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");

function run(command, args) {
  try {
    return execFileSync(command, args, {
      encoding: "utf8",
      timeout: 1200,
      stdio: ["ignore", "pipe", "ignore"],
      env: { ...process.env, LC_ALL: "C" },
    }).trim();
  } catch {
    return null;
  }
}

function result(profile, source) {
  return {
    status: profile === "flat" ? "off" : profile === "adaptive" ? "on" : "unknown",
    desktop: process.env.XDG_CURRENT_DESKTOP || process.env.DESKTOP_SESSION || "Linux desktop",
    source,
  };
}

function detect() {
  const desktop = `${process.env.XDG_CURRENT_DESKTOP || ""} ${process.env.DESKTOP_SESSION || ""}`.toLowerCase();
  if (desktop.includes("gnome")) {
    const profile = run("gsettings", ["get", "org.gnome.desktop.peripherals.mouse", "accel-profile"]);
    if (profile) {
      const value = profile.replaceAll("'", "");
      if (value === "flat") return result("flat", "GNOME settings");
      if (value === "adaptive" || value === "default") return result("adaptive", "GNOME settings");
    }
  }

  if (desktop.includes("kde") || desktop.includes("plasma")) {
    try {
      const configDir = process.env.XDG_CONFIG_HOME || path.join(os.homedir(), ".config");
      const config = fs.readFileSync(path.join(configDir, "kcminputrc"), "utf8");
      const mouseSection = config.match(/^\[Mouse\]([^[]*)/m)?.[1] || "";
      const deviceProfiles = [...config.matchAll(/^\[Libinput\](?:\[[^\]]+\]){2}\[([^\]]+)\]([^[]*)/gm)]
        .filter((match) => !/touchpad|trackpoint|virtual|ydotool/i.test(match[1]))
        .map((match) => match[2].match(/^PointerAccelerationProfile\s*=\s*(\d+)\s*$/m)?.[1])
        .filter((profile) => profile === "1" || profile === "2");
      const globalProfile = mouseSection.match(/^PointerAccelerationProfile\s*=\s*(\d+)\s*$/m)?.[1];
      const profiles = deviceProfiles.length ? deviceProfiles : [globalProfile].filter(Boolean);
      if (profiles.length) {
        const unique = new Set(profiles);
        return {
          ...result(unique.size > 1 ? "unknown" : unique.has("1") ? "flat" : "adaptive", "KDE Plasma settings"),
          status: unique.size > 1 ? "mixed" : unique.has("1") ? "off" : "on",
        };
      }
    } catch {}
  }

  // XInput exposes the active libinput profile on X11. Wayland intentionally
  // skips this: xinput there only sees XWayland devices, not compositor input.
  if (process.env.DISPLAY && !process.env.WAYLAND_DISPLAY) {
    const devices = run("xinput", ["--list", "--short"]);
    const ids = [...(devices || "").matchAll(/^.*?([^\n]*?)id=(\d+).*slave pointer/mg)]
      .filter((match) => !/touchpad|trackpoint|xwayland/i.test(match[1]))
      .map((match) => [match[1].trim(), match[2]]);
    const profiles = ids.map(([name, id]) => {
      const props = run("xinput", ["--list-props", id]) || "";
      const match = props.match(/libinput Accel Profile Enabled[^\n]*:\s*(\d+)\s*,\s*(\d+)/i);
      if (!match) return null;
      return { name, profile: match[1] === "1" ? "adaptive" : match[2] === "1" ? "flat" : null };
    }).filter((entry) => entry?.profile);
    if (profiles.length) {
      const active = new Set(profiles.map((entry) => entry.profile));
      return {
        status: active.size > 1 ? "mixed" : active.has("adaptive") ? "on" : "off",
        desktop: process.env.XDG_CURRENT_DESKTOP || process.env.DESKTOP_SESSION || "X11",
        source: "X11/libinput",
        devices: profiles.map(({ name, profile }) => ({ name, profile })),
      };
    }
  }

  return result("unknown", "This desktop session does not expose a readable mouse acceleration profile");
}

module.exports = { detect };
