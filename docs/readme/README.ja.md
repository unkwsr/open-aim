<p align="center">
  <img src="../../app/build/icon.png" alt="openVaim logo" width="128">
</p>

<h1 align="center">openVaim</h1>

<p align="center">
  いつもランクで回してるマップでウォームアップ。ピーク、フラッシュ、トレードしてくるBot。無料。<br>
  <a href="https://aimpro.world">AimPro</a>にインスパイアされました。
</p>

<details open>
<summary><b>他の言語で読む</b></summary>
<p align="center">
  <a href="../../README.md">English</a> | <a href="README.zh-CN.md">简体中文</a> | <b>日本語</b> | <a href="README.ko.md">한국어</a> | <a href="README.tr.md">Türkçe</a> | <a href="README.es.md">Español</a> | <a href="README.pt-BR.md">Português</a>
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
  <a href="https://github.com/unkwsr/open-aim/releases/latest/download/openVaim-Setup.exe"><b>Windows版ダウンロード</b></a>
  &nbsp;•&nbsp;
  <a href="#クリエイター">シナリオを作る</a>
  &nbsp;•&nbsp;
  <a href="https://github.com/unkwsr/open-aim/releases/latest">更新内容</a>
  &nbsp;•&nbsp;
  <a href="#ソースから起動">ソースから起動</a>
</p>

<p align="center">コミュニティ</p>

<p align="center">
  <a href="https://discord.gg/W2RWG392Rm"><img src="https://img.shields.io/badge/Discord-5865F2?style=for-the-badge&logo=discord&logoColor=white" alt="Discord"></a>
  <a href="https://ko-fi.com/openvaim"><img src="https://img.shields.io/badge/Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white" alt="Support on Ko-fi"></a>
  <a href="https://github.com/unkwsr/open-aim"><img src="https://img.shields.io/github/stars/unkwsr/open-aim?style=for-the-badge&logo=github&label=GitHub&color=24292f" alt="GitHub stars"></a>
</p>

<p align="center">
  <img src="../../docs/images/v1.5/hero-pearl.webp" alt="openVaim round on Pearl" width="100%">
</p>

## 目次

- [ダウンロード](#ダウンロード)
- [1.5の新要素](#15の新要素)
- [シナリオ](#シナリオ)
- [ロビーとプレイリスト](#ロビーとプレイリスト)
- [クリエイター](#クリエイター)
- [コミュニティワークショップ](#コミュニティワークショップ)
- [エージェントとスキン](#エージェントとスキン)
- [設定](#設定)
- [ソースから起動](#ソースから起動)
- [このプロジェクトについて](#このプロジェクトについて)

## ダウンロード

**[openVaim-Setup.exe](https://github.com/unkwsr/open-aim/releases/latest/download/openVaim-Setup.exe)** をダウンロードしてインストール、VALORANTの設定を読み込めば準備完了。
感度もクロスヘアもキー設定もそのまま。

Windows 10/11、WebGL 2対応のGPUならOK。アップデートは変わったファイルだけ。記録も設定も消えません。

## 1.5の新要素

- 新しいロビー：マップを選んで、入る前にBotの湧き位置をチェック
- プレイリスト：ウォームアップを一回組めばコードで共有
- フラクチャー追加
- Aim Rush、Air Tracking、Bot Tracking
- アイソのウルト1v1、Counter Raze Ult（着地前に倒せ）
- ミストブルーム ファントム、プライム クナイ、フェーズガード スプリッター

パッチノート全文：[リリース](https://github.com/unkwsr/open-aim/releases)。

## シナリオ

12マップ・87シナリオ：Abyss, Ascent, Bind, Corrode, Fracture, Haven, Icebox, Lotus,
Pearl, Split, Summit, Sunset。

- **プリエイム：** 本番みたいにAメインをクリア、よく見る角は全部
- **サイト防衛・リテイク：** 攻めてくるBotを止めるか、1vXでリテイク
- **アンチフラッシュ：** フラッシュを避けて、そのまま撃ち合いに勝つ
- **トラッキング：** レレレ撃ちやバニーホップするBotに合わせ続ける
- **Aim Rush：** 全方向から突っ込んでくる、とにかく撃て
- **Target Workshop：** グリッドショットとか定番のエイム練習

Botのランクは**アイアンからレディアント**まで。高ランクだとやられたらラウンド終了。

<p align="center">
  <img src="../../docs/images/v1.5/lobby-icebox.png" width="100%">
</p>

## ロビーとプレイリスト

マップを選んで、シナリオを選んで、スタート。ラウンド時間、ヘッドショットのみ、最初の武器もシナリオごとに変えられます。

シナリオを**プレイリスト**に入れればウォームアップを一気に回せる。`PL-` コードでフレンドに共有。

<table>
  <tr>
    <td width="50%"><img src="../../docs/images/v1.5/map-picker.webp"></td>
    <td width="50%"><img src="../../docs/images/v1.5/playlists.png"></td>
  </tr>
</table>

## クリエイター

本物のマップや空のアリーナで自分のシナリオを作れます。

- 箱でもコンテナでも段差でもBotを置いて、移動ルートを描く
- 置き、レレレ、ワイドピーク、ラッシュ、毎回違う角から来るハンター
- **コピーキャット：** 自分の動きを録画して、自分みたいに動くBotと戦う
- Botにフラッシュ、トレード、ジグル、しゃがみ、HP最大1000
- レイナ、アイソ、レイズでプレイ
- 遮蔽物、坂、箱を自分で建てる

<p align="center">
  <img src="../../docs/images/v1.5/creator-fracture.webp" width="100%">
</p>

<p align="center">
  <img src="../../docs/images/v1.5/creator-new.webp" width="100%">
</p>

## コミュニティワークショップ

他の人が作ったシナリオで遊んで、自分のも投稿。

- Discordでログインして投稿、いいね、リーダーボード参加
- シナリオごとに共有コードとリーダーボード
- 今週のシナリオとコーチのおすすめ
- シナリオをダウンロードしてオフラインでプレイ

<p align="center">
  <img src="../../docs/images/v1.5/workshop.webp" width="100%">
</p>

## エージェントとスキン

ラウンド中に **N** でジェット、ネオン、チェンバーに切り替え。ダッシュ、アップドラフト、ブレードストーム、ヘッドハンター、トゥール・ド・フォース、全部あります。

**コレクション**でスキンを選択：チャンピオンズ、クロナミ、プライモーディアム、RGX、鬼、ミストブルームなど。
専用サウンド、キルエフェクト、ナイフのインスペクト付き。

<p align="center">
  <img src="../../docs/images/v1.5/agents.webp" width="100%">
</p>

<table>
  <tr>
    <td width="50%"><img src="../../docs/images/v1.5/skin-vandal.webp"></td>
    <td width="50%"><img src="../../docs/images/v1.5/skin-melee.webp"></td>
  </tr>
</table>

## 設定

- **VALORANTから読み込み：** 感度、ADS/スコープ倍率、クロスヘア、キー設定
- **他のゲームから来た？** CS2、Apex、OW2、CoD、Destiny 2の感度を変換
- **FPS：** モニターに合わせる、無制限、好きな上限
- **言語：** English、한국어、日本語、中文
- **ラウンド後：** 命中率、一発ごとのエラーグラフ、ラウンド全体のリプレイ
- データは全部自分のPCに保存。ネットが要るのはワークショップだけ。

## ソースから起動

[Node.js](https://nodejs.org) 20以上と、`base/` と `app/site/` にゲームファイルが必要です
（[docs/game-files.md](../../docs/game-files.md) を参照）。

```bash
git clone https://github.com/unkwsr/open-aim.git
cd open-aim/app
npm install
npm start
```

`npm run build` でインストーラーを作成。詳しくは [docs/architecture.md](../../docs/architecture.md)、
[docs/scenario-format.md](../../docs/scenario-format.md)。

ポート8000が使われているなら `--port=8001` で起動。

## このプロジェクトについて

openVaimはVALORANTコミュニティのために作られた、無料の非営利プロジェクトです。目的はただ一つ、
エイムに苦戦しているプレイヤーが自分のペースで上達して、VALORANTをもっと楽しめるようにすること。

応援したい方は<a href="https://ko-fi.com/openvaim">Ko-fi</a>で支援できます。支援金はワークショップのサーバーと開発に使われます。

openVaimはRiot Gamesとは関係がなく、Riot Gamesによる承認やスポンサーも受けていません。VALORANTおよび関連する名称、マップ、アートはすべてRiot Gamesに帰属します。

---

<sub>
MITライセンス。<a href="https://www.electronjs.org">Electron</a> と <a href="https://threejs.org">three.js</a> で作られています。
ファンプロジェクトであり、Riot Gamesとは関係なく、承認も受けていません。VALORANTとそのマップはRiot Gamesに帰属します。
</sub>
