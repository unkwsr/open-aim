<p align="center">
  <img src="app/build/icon.png" alt="openVaim logo" width="128">
</p>

<h1 align="center">openVaim</h1>

<p align="center">
  Warm up on the maps you actually queue. Bots that peek, flash and trade you. Free.<br>
  Inspired by <a href="https://aimpro.world">AimPro</a>.
</p>

<details open>
<summary><b>Read this in other languages</b></summary>
<p align="center">
  <b>English</b> | <a href="docs/readme/README.zh-CN.md">简体中文</a> | <a href="docs/readme/README.ja.md">日本語</a> | <a href="docs/readme/README.ko.md">한국어</a> | <a href="docs/readme/README.tr.md">Türkçe</a> | <a href="docs/readme/README.es.md">Español</a> | <a href="docs/readme/README.pt-BR.md">Português</a>
</p>
</details>

<p align="center">
  <a href="https://discord.gg/W2RWG392Rm"><img src="https://img.shields.io/badge/Discord-chat%20with%20us-5865F2?logo=discord&logoColor=white" alt="Discord" height="28"></a>
  <a href="https://ko-fi.com/openvaim"><img src="https://img.shields.io/badge/Ko--fi-support%20us-FF5E5B?logo=ko-fi&logoColor=white" alt="Ko-fi" height="28"></a>
</p>

<p align="center">
  <a href="https://github.com/unkwsr/open-aim/releases/latest"><img src="https://img.shields.io/github/v/release/unkwsr/open-aim?label=version&color=e8333a" alt="Latest version"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-44cc11" alt="MIT license"></a>
  <a href="https://github.com/unkwsr/open-aim/releases"><img src="https://img.shields.io/github/downloads/unkwsr/open-aim/total?label=downloads&color=44cc11" alt="Downloads"></a>
  <img src="https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-0078d4" alt="Windows 10 and 11">
</p>

<p align="center">
  <a href="https://github.com/unkwsr/open-aim/releases/latest/download/openVaim-Setup.exe"><b>Download for Windows</b></a>
  &nbsp;•&nbsp;
  <a href="#creator">Make a scenario</a>
  &nbsp;•&nbsp;
  <a href="https://github.com/unkwsr/open-aim/releases/latest">What's new</a>
  &nbsp;•&nbsp;
  <a href="#run-from-source">Run from source</a>
</p>

<p align="center">Join us on</p>

<p align="center">
  <a href="https://discord.gg/W2RWG392Rm"><img src="https://img.shields.io/badge/Discord-5865F2?style=for-the-badge&logo=discord&logoColor=white" alt="Discord"></a>
  <a href="https://ko-fi.com/openvaim"><img src="https://img.shields.io/badge/Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white" alt="Support on Ko-fi"></a>
  <a href="https://github.com/unkwsr/open-aim"><img src="https://img.shields.io/github/stars/unkwsr/open-aim?style=for-the-badge&logo=github&label=GitHub&color=24292f" alt="GitHub stars"></a>
</p>

<p align="center">
  <img src="docs/images/v1.5/hero-pearl.webp" alt="openVaim round on Pearl" width="100%">
</p>

## Contents

- [Download](#download)
- [What's new in 1.5](#whats-new-in-15)
- [Scenarios](#scenarios)
- [Lobby and playlists](#lobby-and-playlists)
- [Creator](#creator)
- [Community Workshop](#community-workshop)
- [Agents and skins](#agents-and-skins)
- [Settings](#settings)
- [Run from source](#run-from-source)
- [Code signing policy](#code-signing-policy)
- [About](#about)

## Download

Grab **[openVaim-Setup.exe](https://github.com/unkwsr/open-aim/releases/latest/download/openVaim-Setup.exe)**, install, import your VALORANT settings and you're in.
Same sens, same crosshair, same binds.

Windows 10/11, any GPU with WebGL 2. Updates only pull what changed, your stuff stays.

### Mac

For Apple Silicon Macs with macOS 27. Get `openVaim-mac.zip` from [the latest release](https://github.com/unkwsr/open-aim/releases/latest) that has one, unzip it and open the app. There is no installer. The first launch downloads the game (about 5 GB, 20 GB free space needed).

The app is not notarized by Apple, so macOS blocks it the first time. Allow it in System Settings > Privacy & Security.

Rounds run in the Windows engine through [Mach9](https://github.com/athei/mach9), a Wine build for Apple Silicon. Importing workshop drills into the editor does not work on Mac yet.

### Linux

For x86-64 Linux. Get `openVaim-linux-x86_64.AppImage` or `openVaim-linux-x86_64.deb` from
[the latest release](https://github.com/unkwsr/open-aim/releases/latest) that has one, and run it
(or install the deb with your package manager). There is no installer for the game itself: the first
launch downloads the game files and a Windows `node.exe` (about 5 GB, 20 GB free space needed),
and checks every file.

Rounds run in the Windows engine through your system's [Wine](https://www.winehq.org/) (Wine 10+,
with vkd3d/D3D11 support; install it from your distribution, for example `sudo apt install wine`).
A Vulkan-capable GPU is recommended. Importing workshop drills into the editor does not work on
Linux yet.

## What's new in 1.5

- New lobby, pick a map and see where bots spawn before you load in
- Playlists, queue your warmup once and share it with a code
- Fracture
- Aim Rush, Air Tracking, Bot Tracking
- Iso ult duel and Counter Raze Ult (kill her before she lands)
- Mystbloom Phantom, Prime Kunai, Phaseguard Splitter

Full patch notes: [releases](https://github.com/unkwsr/open-aim/releases).

## Scenarios

87 scenarios on 12 maps: Abyss, Ascent, Bind, Corrode, Fracture, Haven, Icebox, Lotus,
Pearl, Split, Summit, Sunset.

- **Pre-aim:** clear A Main like it's a real round, every common angle
- **Holds and retakes:** sit on site while they push, or retake it 1vX
- **Anti-flash:** turn the flash, then hit the swing
- **Tracking:** stick to ADAD spammers and bhoppers
- **Aim Rush:** they come from everywhere, just keep clicking
- **Target Workshop:** gridshot and the usual aim trainer stuff

Set the bots anywhere from **Iron to Radiant**. On high ranks they kill you and the round's over.

<p align="center">
  <img src="docs/images/v1.5/lobby-icebox.png" width="100%">
</p>

## Lobby and playlists

Pick a map, pick a scenario, go. Change round length, turn on headshots only, pick your gun.

Put scenarios in a **playlist** and run your whole warmup in one go. Send it to your friends
with a `PL-` code.

<table>
  <tr>
    <td width="50%"><img src="docs/images/v1.5/map-picker.webp"></td>
    <td width="50%"><img src="docs/images/v1.5/playlists.png"></td>
  </tr>
</table>

## Creator

Make your own scenarios on real maps or in a blank arena.

- Put bots on any box, crate or ledge and draw where they walk
- Holders, strafers, wide swingers, rushers, Hunters that pick a new peek every time
- **Copycat:** record your own movement and fight a bot that plays like you
- Bots can flash, trade, jiggle, crouch, tank up to 1000 HP
- Play as Reyna, Iso or Raze
- Build your own cover, ramps and boxes

<p align="center">
  <img src="docs/images/v1.5/creator-fracture.webp" width="100%">
</p>

<p align="center">
  <img src="docs/images/v1.5/creator-new.webp" width="100%">
</p>

## Community Workshop

Play what other people made, post your own.

- Log in with Discord to upload, like and get on the leaderboard
- Every scenario has a code and its own leaderboard
- Scenario of the Week and coach picks
- Download scenarios and play them offline

<p align="center">
  <img src="docs/images/v1.5/workshop.webp" width="100%">
</p>

## Agents and skins

Hit **N** mid-round to switch to Jett, Neon or Chamber. Dash, updraft, Blade Storm, Headhunter, Tour de Force, all there.

Skins in **Collection**: Champions, Kuronami, Primordium, RGX, Oni, Mystbloom and more,
with their own sounds, finishers and knife inspects.

<p align="center">
  <img src="docs/images/v1.5/agents.webp" width="100%">
</p>

<table>
  <tr>
    <td width="50%"><img src="docs/images/v1.5/skin-vandal.webp"></td>
    <td width="50%"><img src="docs/images/v1.5/skin-melee.webp"></td>
  </tr>
</table>

## Settings

- **Import from VALORANT:** sens, ADS/scope multipliers, crosshair, binds
- **Coming from another game?** Sens converter for CS2, Apex, OW2, CoD, Destiny 2
- **FPS:** match your monitor, uncapped or your own cap
- **Languages:** English, 한국어, 日本語, 中文
- **After the round:** hit rate, a per-shot error graph and a replay of the whole round
- Everything's saved on your PC. Internet only needed for the Workshop.

## Run from source

Need [Node.js](https://nodejs.org) 20+ and the game files in `base/` and `app/site/`
(see [docs/game-files.md](docs/game-files.md)).

```bash
git clone https://github.com/unkwsr/open-aim.git
cd open-aim/app
npm install
npm start
```

`npm run build` makes the installer. On a Mac, `OPENVAIM_MANIFEST=<the release's openVaim-manifest.json> npm run build:mac` makes the app; on Linux, `OPENVAIM_MANIFEST=<the release's openVaim-manifest.json> npm run build:linux` makes the AppImage and deb. More in [docs/architecture.md](docs/architecture.md)
and [docs/scenario-format.md](docs/scenario-format.md).

Port 8000 taken? Start it with `--port=8001`.

## Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

Signed releases are built by [GitHub Actions](.github/workflows/windows-installer.yml) from this repository.

- Author, reviewer and approver: [unkwsr](https://github.com/unkwsr)

**Privacy:** openVaim connects to GitHub for game files, skins and updates, and to the openVaim Workshop server
for shared drills, playlists, leaderboards and replays. The AIMVAL card loads its clips from bambooz.dev, and
"Install AIMVAL" downloads AIMVAL's setup from GitHub. Your settings and training history are kept on your PC.

## About

openVaim is a free, non-profit project made for the VALORANT community. Its only goal is to make
VALORANT more fun for players who struggle with their aim, so they can get better at their own pace.

If you want to help, you can support openVaim on <a href="https://ko-fi.com/openvaim">Ko-fi</a>. Donations go to the Workshop server and development.

openVaim is not affiliated with, endorsed or sponsored by Riot Games. VALORANT and all related names,
maps and art belong to Riot Games.

---

<sub>
MIT licensed. Built with <a href="https://www.electronjs.org">Electron</a> and <a href="https://threejs.org">three.js</a>.
Fan project, not affiliated with or endorsed by Riot Games. VALORANT and its maps belong to Riot Games.
</sub>
