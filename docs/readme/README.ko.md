<p align="center">
  <img src="../../app/build/icon.png" alt="openVaim logo" width="128">
</p>

<h1 align="center">openVaim</h1>

<p align="center">
  실제로 큐 돌리는 맵에서 몸 푸세요. 피킹, 플래시, 트레이드까지 하는 봇. 무료.<br>
  <a href="https://aimpro.world">AimPro</a>에서 영감을 받았습니다.
</p>

<details open>
<summary><b>다른 언어로 읽기</b></summary>
<p align="center">
  <a href="../../README.md">English</a> | <a href="README.zh-CN.md">简体中文</a> | <a href="README.ja.md">日本語</a> | <b>한국어</b> | <a href="README.tr.md">Türkçe</a> | <a href="README.es.md">Español</a> | <a href="README.pt-BR.md">Português</a>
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
  <a href="https://github.com/unkwsr/open-aim/releases/latest/download/openVaim-Setup.exe"><b>Windows용 다운로드</b></a>
  &nbsp;•&nbsp;
  <a href="#크리에이터">시나리오 만들기</a>
  &nbsp;•&nbsp;
  <a href="https://github.com/unkwsr/open-aim/releases/latest">업데이트 내용</a>
  &nbsp;•&nbsp;
  <a href="#소스로-실행">소스로 실행</a>
</p>

<p align="center">커뮤니티</p>

<p align="center">
  <a href="https://discord.gg/W2RWG392Rm"><img src="https://img.shields.io/badge/Discord-5865F2?style=for-the-badge&logo=discord&logoColor=white" alt="Discord"></a>
  <a href="https://ko-fi.com/openvaim"><img src="https://img.shields.io/badge/Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white" alt="Support on Ko-fi"></a>
  <a href="https://github.com/unkwsr/open-aim"><img src="https://img.shields.io/github/stars/unkwsr/open-aim?style=for-the-badge&logo=github&label=GitHub&color=24292f" alt="GitHub stars"></a>
</p>

<p align="center">
  <img src="../../docs/images/v1.5/hero-pearl.webp" alt="openVaim round on Pearl" width="100%">
</p>

## 목차

- [다운로드](#다운로드)
- [1.5 업데이트](#15-업데이트)
- [시나리오](#시나리오)
- [로비와 플레이리스트](#로비와-플레이리스트)
- [크리에이터](#크리에이터)
- [커뮤니티 워크숍](#커뮤니티-워크숍)
- [요원과 스킨](#요원과-스킨)
- [설정](#설정)
- [소스로 실행](#소스로-실행)
- [소개](#소개)

## 다운로드

**[openVaim-Setup.exe](https://github.com/unkwsr/open-aim/releases/latest/download/openVaim-Setup.exe)** 받아서 설치하고, 발로란트 설정 불러오면 끝.
감도, 크로스헤어, 키 설정 그대로.

Windows 10/11, WebGL 2 되는 그래픽카드면 OK. 업데이트는 바뀐 파일만 받고, 기록과 설정은 그대로 남아요.

## 1.5 업데이트

- 새 로비: 맵 고르고, 들어가기 전에 봇 스폰 위치 확인
- 플레이리스트: 몸풀기 루틴 한 번 짜두고 코드로 공유
- 프랙처 추가
- Aim Rush, Air Tracking, Bot Tracking
- 아이소 궁 1:1, Counter Raze Ult (착지 전에 잡기)
- 미스트블룸 팬텀, 프라임 쿠나이, 페이즈가드 스플리터

전체 패치 노트: [릴리스](https://github.com/unkwsr/open-aim/releases).

## 시나리오

12개 맵, 시나리오 87개: Abyss, Ascent, Bind, Corrode, Fracture, Haven, Icebox, Lotus,
Pearl, Split, Summit, Sunset.

- **프리에임:** 실전처럼 A 메인 정리, 자주 보는 각 전부
- **사이트 홀드 / 리테이크:** 밀려오는 봇 막거나 1vX 리테이크
- **안티 플래시:** 섬광 돌리고 바로 피킹 받아치기
- **트래킹:** AD 무빙, 버니합 하는 봇 따라가기
- **Aim Rush:** 사방에서 달려옴, 그냥 계속 쏘세요
- **Target Workshop:** 그리드샷 같은 기본 에임 연습

봇 티어는 **아이언부터 레디언트까지**. 높은 티어에선 죽으면 라운드 끝.

<p align="center">
  <img src="../../docs/images/v1.5/lobby-icebox.png" width="100%">
</p>

## 로비와 플레이리스트

맵 고르고, 시나리오 고르고, 시작. 라운드 시간, 헤드샷만, 시작 총기도 시나리오마다 설정 가능.

시나리오을 **플레이리스트**에 넣으면 몸풀기를 한 번에 쭉. `PL-` 코드로 친구한테 공유.

<table>
  <tr>
    <td width="50%"><img src="../../docs/images/v1.5/map-picker.webp"></td>
    <td width="50%"><img src="../../docs/images/v1.5/playlists.png"></td>
  </tr>
</table>

## 크리에이터

실제 맵이나 빈 아레나에서 나만의 시나리오 만들기.

- 박스, 상자, 난간 어디든 봇 배치하고 이동 경로 그리기
- 홀드, AD 무빙, 와이드 피킹, 러시, 매번 다른 각으로 들어오는 헌터
- **카피캣:** 내 무빙을 녹화해서 나처럼 움직이는 봇이랑 싸우기
- 봇이 섬광, 트레이드, 지글, 앉기, 최대 HP 1000까지
- 레이나, 아이소, 레이즈로 플레이
- 엄폐물, 경사로, 박스 직접 짓기

<p align="center">
  <img src="../../docs/images/v1.5/creator-fracture.webp" width="100%">
</p>

<p align="center">
  <img src="../../docs/images/v1.5/creator-new.webp" width="100%">
</p>

## 커뮤니티 워크숍

다른 사람이 만든 시나리오 하고, 내 시나리오도 올리기.

- 디스코드로 로그인해서 업로드, 좋아요, 리더보드 등록
- 시나리오마다 공유 코드랑 리더보드
- 이주의 시나리오, 코치 추천
- 시나리오 다운로드해서 오프라인으로 플레이

<p align="center">
  <img src="../../docs/images/v1.5/workshop.webp" width="100%">
</p>

## 요원과 스킨

라운드 중 **N** 눌러서 제트, 네온, 체임버로 변경. 대시, 상승 기류, 칼날 폭풍, 헤드헌터, 역작 다 있어요.

**컬렉션**에서 스킨 선택: 챔피언스, 쿠로나미, 프라이모디움, RGX, 오니, 미스트블룸 등.
전용 사운드, 킬 이펙트, 칼 인스펙트까지.

<p align="center">
  <img src="../../docs/images/v1.5/agents.webp" width="100%">
</p>

<table>
  <tr>
    <td width="50%"><img src="../../docs/images/v1.5/skin-vandal.webp"></td>
    <td width="50%"><img src="../../docs/images/v1.5/skin-melee.webp"></td>
  </tr>
</table>

## 설정

- **발로란트 설정 불러오기:** 감도, 정조준/스코프 배율, 크로스헤어, 키 설정
- **다른 게임에서 오셨나요?** CS2, 에이펙스, 오버워치 2, CoD, 데스티니 2 감도 변환
- **FPS:** 모니터 주사율, 무제한, 원하는 값
- **언어:** English, 한국어, 日本語, 中文
- **라운드 끝나고:** 명중률, 샷마다 에러 그래프, 라운드 전체 리플레이
- 기록은 전부 내 PC에 저장. 인터넷은 워크숍만 필요.

## 소스로 실행

[Node.js](https://nodejs.org) 20 이상, `base/`와 `app/site/`에 게임 파일 필요
([docs/game-files.md](../../docs/game-files.md) 참고).

```bash
git clone https://github.com/unkwsr/open-aim.git
cd open-aim/app
npm install
npm start
```

`npm run build`로 설치 파일 생성. 자세한 건 [docs/architecture.md](../../docs/architecture.md),
[docs/scenario-format.md](../../docs/scenario-format.md).

8000번 포트가 이미 쓰이고 있으면 `--port=8001`로 실행.

## 소개

openVaim은 발로란트 커뮤니티를 위해 만든 무료 비영리 프로젝트입니다. 목표는 하나, 에임이 어려운
플레이어들도 자기 속도에 맞춰 실력을 키우면서 발로란트를 더 재밌게 즐길 수 있게 하는 것.

돕고 싶다면 <a href="https://ko-fi.com/openvaim">Ko-fi</a>에서 후원할 수 있고, 후원금은 워크숍 서버와 개발에 쓰입니다.

openVaim은 Riot Games와 관련이 없으며, Riot Games의 승인이나 후원을 받지 않았습니다. VALORANT와 관련 이름, 맵, 아트는 모두 Riot Games 소유입니다.

---

<sub>
MIT 라이선스. <a href="https://www.electronjs.org">Electron</a>, <a href="https://threejs.org">three.js</a>로 제작.
팬 프로젝트이며 Riot Games와 관련이 없고 승인받지 않았습니다. VALORANT와 맵은 Riot Games 소유입니다.
</sub>
