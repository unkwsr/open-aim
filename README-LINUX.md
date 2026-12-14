<p align="center">
  <img src="app/build/icon.png" alt="openVaim logo" width="128">
</p>

<h1 align="center">openVaim for Linux</h1>

<p align="center">
  Warm up on the maps you actually queue. Bots that peek, flash and trade you. Free.<br>
  Linux support is experimental and under active development.
</p>

<p align="center">
  <a href="https://discord.gg/W2RWG392Rm">Discord</a> ·
  <a href="https://ko-fi.com/openvaim">Support development</a> ·
  <a href="https://github.com/whitehai11/open-aim/tree/main">Main branch</a>
</p>

## Install

The installer detects your desktop environment, downloads the latest Linux AppImage, and adds openVaim to your applications menu. It installs in your home directory and does not need administrator access.

```bash
curl -fsSL https://raw.githubusercontent.com/whitehai11/open-aim/linux/scripts/install-linux.sh | bash
```

The installer needs `curl`, `python3`, and `sha256sum`. It verifies the release asset's SHA-256 digest before installing it. KDE Plasma's menu cache is refreshed when the corresponding command is available.

Linux packages are attached to published releases by the Linux release workflow. Until a release includes an AppImage, the installer will explain that no Linux package is available yet.

## Updates

The in-app updater checks GitHub releases while open. AppImage installations replace the current AppImage after download verification. Debian package installations use the desktop authentication prompt to install the verified package.

## Features

- 87 scenarios across 12 maps, with bots from Iron to Radiant
- Pre-aim, holds, retakes, anti-flash, tracking and Aim Rush drills
- Playlists to queue a full warmup
- Creator for custom drills, bot routes and movement recordings
- Community Workshop for publishing and downloading drills
- Sensitivity conversion, crosshair tools, frame limiter and round statistics
- Interface languages: English, 한국어, 日本語 and 中文

<p align="center">
  <img src="docs/images/v1.5/lobby-icebox.png" width="100%" alt="openVaim lobby">
</p>

## Community Workshop

The Workshop needs an internet connection. Sign in with Discord to publish, like and rate drills. Downloaded drills can be played offline.

## Mouse acceleration detection

Linux acceleration is detected from readable GNOME or KDE settings, and from libinput properties on X11. If the desktop does not expose a reliable setting, the app keeps the calibration warning visible instead of guessing.

## Build and run from source

Use a 64-bit Linux desktop, Node.js 20 or newer, and the required game files in `base/` and `app/site/` (see [docs/game-files.md](docs/game-files.md)). A WebGL 2 capable graphics device is required.

```bash
git clone --branch linux https://github.com/whitehai11/open-aim.git
cd open-aim
bash scripts/build-linux.sh
```

To run the development app without packaging it:

```bash
bash scripts/run-linux.sh
```

The builder creates AppImage and Debian packages in `app/dist/`. More on the local server and app structure: [docs/architecture.md](docs/architecture.md).

## Data and troubleshooting

Settings, Workshop sign-in and training history are stored in the Linux user profile. Backups are kept separately in your user data directory.

If the app cannot start, confirm that the required game files exist and that your graphics drivers support WebGL 2. For a Workshop issue, check your connection and use **Refresh** in the Workshop.

## About

openVaim is a free, non-profit community project inspired by AimPro. It is not affiliated with, endorsed or sponsored by Riot Games. VALORANT and all related names, maps and art belong to Riot Games.

MIT licensed. Built with <a href="https://www.electronjs.org">Electron</a> and <a href="https://threejs.org">three.js</a>.
