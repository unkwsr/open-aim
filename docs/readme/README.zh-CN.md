<p align="center">
  <img src="../../app/build/icon.png" alt="openVaim logo" width="128">
</p>

<h1 align="center">openVaim</h1>

<p align="center">
  在你真正排位的地图上热身。会架枪、闪光、补枪的 Bot。免费。<br>
  灵感来自 <a href="https://aimpro.world">AimPro</a>。
</p>

<details open>
<summary><b>阅读其他语言版本</b></summary>
<p align="center">
  <a href="../../README.md">English</a> | <b>简体中文</b> | <a href="README.ja.md">日本語</a> | <a href="README.ko.md">한국어</a> | <a href="README.tr.md">Türkçe</a> | <a href="README.es.md">Español</a> | <a href="README.pt-BR.md">Português</a>
</p>
</details>

<p align="center">
  <a href="https://discord.gg/W2RWG392Rm"><img src="https://img.shields.io/badge/Discord-chat%20with%20us-5865F2?logo=discord&logoColor=white" alt="Discord" height="28"></a>
  <a href="https://ko-fi.com/openvaim"><img src="https://img.shields.io/badge/Ko--fi-support%20us-FF5E5B?logo=ko-fi&logoColor=white" alt="Ko-fi" height="28"></a>
</p>

<p align="center">
  <a href="https://github.com/unkwsr/open-aim/releases/latest"><img src="https://img.shields.io/github/v/release/unkwsr/open-aim?label=version&color=e8333a" alt="Latest version"></a>
  <a href="../../LICENSE"><img src="https://img.shields.io/badge/license-MIT-44cc11" alt="MIT license"></a>
  <a href="https://github.com/unkwsr/open-aim/releases"><img src="https://img.shields.io/github/downloads/unkwsr/open-aim/total?label=downloads&color=44cc11" alt="Downloads"></a>
  <img src="https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-0078d4" alt="Windows 10 and 11">
</p>

<p align="center">
  <a href="https://github.com/unkwsr/open-aim/releases/latest/download/openVaim-Setup.exe"><b>下载 Windows 版</b></a>
  &nbsp;•&nbsp;
  <a href="#编辑器">制作场景</a>
  &nbsp;•&nbsp;
  <a href="https://github.com/unkwsr/open-aim/releases/latest">更新内容</a>
  &nbsp;•&nbsp;
  <a href="#从源码运行">从源码运行</a>
</p>

<p align="center">加入我们</p>

<p align="center">
  <a href="https://discord.gg/W2RWG392Rm"><img src="https://img.shields.io/badge/Discord-5865F2?style=for-the-badge&logo=discord&logoColor=white" alt="Discord"></a>
  <a href="https://ko-fi.com/openvaim"><img src="https://img.shields.io/badge/Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white" alt="Support on Ko-fi"></a>
  <a href="https://github.com/unkwsr/open-aim"><img src="https://img.shields.io/github/stars/unkwsr/open-aim?style=for-the-badge&logo=github&label=GitHub&color=24292f" alt="GitHub stars"></a>
</p>

<p align="center">
  <img src="../../docs/images/v1.5/hero-pearl.webp" alt="openVaim round on Pearl" width="100%">
</p>

## 目录

- [下载](#下载)
- [1.5 新内容](#15-新内容)
- [场景](#场景)
- [大厅和训练列表](#大厅和训练列表)
- [编辑器](#编辑器)
- [创意工坊](#创意工坊)
- [特工和皮肤](#特工和皮肤)
- [设置](#设置)
- [从源码运行](#从源码运行)
- [关于](#关于)

## 下载

下载 **[openVaim-Setup.exe](https://github.com/unkwsr/open-aim/releases/latest/download/openVaim-Setup.exe)**，安装，导入你的 VALORANT 设置就能开练。
灵敏度、准星、键位全都一样。

Windows 10/11，支持 WebGL 2 的显卡就行。更新只下载改动的文件，记录和设置都会保留。

## 1.5 新内容

- 新大厅：选地图，进去之前就能看到 Bot 刷在哪
- 训练列表：热身流程排一次，用代码分享
- 新地图：Fracture
- Aim Rush、Air Tracking、Bot Tracking
- Iso 大招单挑，Counter Raze Ult（在她落地前打死她）
- 神秘花园幻影、Prime 苦无、Phaseguard 分裂者

完整更新日志：[releases](https://github.com/unkwsr/open-aim/releases)。

## 场景

12 张地图，87 个场景：Abyss, Ascent, Bind, Corrode, Fracture, Haven, Icebox, Lotus,
Pearl, Split, Summit, Sunset。

- **预瞄：** 像真实对局一样清 A 大，常见点位一个不漏
- **守点 / 回防：** 守住包点，或者 1vX 回防
- **反闪：** 转身躲闪，然后赢下对枪
- **跟枪：** 跟住 AD 拉扯和连跳的 Bot
- **Aim Rush：** 四面八方冲过来，一直打就对了
- **Target Workshop：** Gridshot 之类的常规练枪

Bot 段位从 **黑铁到辐能**。高段位被打死这回合就结束。

<p align="center">
  <img src="../../docs/images/v1.5/lobby-icebox.png" width="100%">
</p>

## 大厅和训练列表

选地图，选场景，开打。每个场景都能改回合时长、只算爆头、出生武器。

把场景放进 **训练列表**，一口气练完整套热身。用 `PL-` 代码发给朋友。

<table>
  <tr>
    <td width="50%"><img src="../../docs/images/v1.5/map-picker.webp"></td>
    <td width="50%"><img src="../../docs/images/v1.5/playlists.png"></td>
  </tr>
</table>

## 编辑器

在真实地图或空白场地里做你自己的场景。

- 箱子、货柜、台子上都能放 Bot，再画出它们的走位
- 架枪、AD 拉扯、大拉、Rush，还有每次换角度出来的猎手
- **复刻 Bot：** 录下你自己的身法，跟一个跟你一样走位的 Bot 对枪
- Bot 可以闪光、补枪、拉扯、蹲、血量最高 1000
- 可以用 Reyna、Iso、Raze
- 自己搭掩体、坡道和箱子

<p align="center">
  <img src="../../docs/images/v1.5/creator-fracture.webp" width="100%">
</p>

<p align="center">
  <img src="../../docs/images/v1.5/creator-new.webp" width="100%">
</p>

## 创意工坊

玩别人做的场景，也能发布你自己的场景。

- 用 Discord 登录来上传、点赞、上排行榜
- 每个场景都有分享码和自己的排行榜
- 本周场景和教练推荐
- 下载场景离线玩

<p align="center">
  <img src="../../docs/images/v1.5/workshop.webp" width="100%">
</p>

## 特工和皮肤

回合中按 **N** 切换 Jett、Neon、Chamber。冲刺、上升气流、刀锋风暴、猎头、致命一击，全都有。

在 **收藏** 里选皮肤：冠军、Kuronami、Primordium、RGX、Oni、神秘花园等，
自带音效、击杀特效和刀具检视动作。

<p align="center">
  <img src="../../docs/images/v1.5/agents.webp" width="100%">
</p>

<table>
  <tr>
    <td width="50%"><img src="../../docs/images/v1.5/skin-vandal.webp"></td>
    <td width="50%"><img src="../../docs/images/v1.5/skin-melee.webp"></td>
  </tr>
</table>

## 设置

- **导入 VALORANT 设置：** 灵敏度、开镜/狙击倍率、准星、键位
- **从别的游戏来的？** 支持 CS2、Apex、守望先锋 2、CoD、命运 2 灵敏度换算
- **帧数：** 跟随显示器、不限帧或自定义上限
- **语言：** English、한국어、日本語、中文
- **打完一局：** 命中率、每一枪的误差图、整回合回放
- 所有数据都存在你自己电脑上。只有创意工坊需要联网。

## 从源码运行

需要 [Node.js](https://nodejs.org) 20+，以及放在 `base/` 和 `app/site/` 里的游戏文件
（见 [docs/game-files.md](../../docs/game-files.md)）。

```bash
git clone https://github.com/unkwsr/open-aim.git
cd open-aim/app
npm install
npm start
```

`npm run build` 生成安装包。更多见 [docs/architecture.md](../../docs/architecture.md)
和 [docs/scenario-format.md](../../docs/scenario-format.md)。

8000 端口被占用？用 `--port=8001` 启动。

## 关于

openVaim 是一个为 VALORANT 社区制作的免费非营利项目。唯一的目的，就是让枪法有困难的玩家也能按自己的节奏进步，
把 VALORANT 玩得更开心。

想支持的话，可以在 <a href="https://ko-fi.com/openvaim">Ko-fi</a> 上赞助，赞助会用于创意工坊服务器和开发。

openVaim 与 Riot Games 无关，未获 Riot Games 认可或赞助。VALORANT 及相关名称、地图和美术均归 Riot Games 所有。

---

<sub>
MIT 许可。使用 <a href="https://www.electronjs.org">Electron</a> 和 <a href="https://threejs.org">three.js</a> 制作。
粉丝项目，与 Riot Games 无关，也未获其认可。VALORANT 及其地图归 Riot Games 所有。
</sub>
