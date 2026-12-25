/* vc-ui icons: ONE icon set for the whole UI, drawn like VALORANT's own HUD/kill-feed glyphs: SOLID silhouettes on a
   24 px grid, hard 45° cuts, details knocked out of the shape (not drawn on top), one optical weight.
   One hidden <svg> sprite with <symbol id="vci-NAME">, plus a mask URL per icon (--vci-m-NAME on :root) for places
   that can only draw with CSS (pseudo elements over openVaim's own bundle).
     window.__vcIcon(name, cls?)      -> <svg class="vci ..."><use href="#vci-name"/></svg> element
     window.__vcIconHTML(name, cls?)  -> the same as a string (for innerHTML templates)
   Scripts that may run before this one write the same <svg><use> markup themselves: <use> resolves once the sprite is in.
   Parts (|-separated): plain = solid fill (evenodd: inner sub-paths are holes) · "l:" heavy stroke (bars, arrows)
   · "f:" facet, the same ink at lower opacity (fold / bevel) · "x:" knock-out stroke · "X:" knock-out fill
   · "o:" solid drawn over the knock-outs
   · "i:" fill shown only in the on state (.vci--fill or an active/pressed parent), for toggles like bookmark/heart.
   Colour is currentColor; the "active" look is a colour change (vc-ui/icons.css). */
(() => {
  if (window.__vcIcon) return;
  const OCT = "M8.5 2h7L22 8.5v7L15.5 22h-7L2 15.5v-7Z";
  const I = {
    // nav
    training: "M12 1 23 12 12 23 1 12Z|X:M10.9 4.5h2.2v5h-2.2ZM10.9 14.5h2.2v5h-2.2ZM4.5 10.9h5v2.2h-5ZM14.5 10.9h5v2.2h-5Z",
    target: OCT + "M9.6 5.6h4.8l4 4v4.8l-4 4H9.6l-4-4V9.6Z|M12 8.2 15.8 12 12 15.8 8.2 12Z",
    workshop: "M9 7.5 14.5 2 16.5 4 15 5.5 18.5 9 20 7.5 22 9.5 16.5 15Z|M11.6 10.4 13.6 12.4 4.5 21.5 2.5 19.5Z",
    history: "M10 3h6.5L22 8.5v7L16.5 21H10l-3.5-3.5 2-2L11 18h4.5l3.5-3.5v-5L15.5 6H11L9 8l2 2H3.5V2.5l2 2Z|M12.25 7.5h2.25v4.6l3 2.1-1.3 1.85-3.95-2.75Z",
    collection: "M8 2h12.5L22 3.5V17h-2.6V4.6H8Z|M3.5 6.5h12L17 8v14H5L3.5 20.5Z|X:M10.25 10.5 13 14l-2.75 3.5L7.5 14Z",
    settings: "M8.88 4.42 9.81 1.22h4.38l.97 3.21 2.92-1.6 3.09 3.09-1.59 2.96 3.2.93v4.38l-3.21.97 1.6 2.92-3.09 3.09-2.96-1.59-.93 3.2H9.81l-.97-3.21-2.92 1.6-3.09-3.09 1.59-2.96-3.2-.93V9.81l3.21-.97-1.6-2.92 3.09-3.09ZM15.6 12l-1.8-3.12h-3.6L8.4 12l1.8 3.12h3.6Z",
    // actions
    search: "M7.5 2h6L18 6.5v6L13.5 17h-6L3 12.5v-6ZM8.6 5 6 7.6v3.8L8.6 14h3.8l2.6-2.6V7.6L12.4 5Z|M14.2 15.9l1.8-1.8 6 6-1.9 1.9Z",
    "zoom-in": "M7.5 2h6L18 6.5v6L13.5 17h-6L3 12.5v-6Z|M14.2 15.9l1.8-1.8 6 6-1.9 1.9Z|X:M9.4 5.5h2.2v3h3v2.2h-3v3H9.4v-3h-3V8.5h3Z",
    "zoom-out": "M7.5 2h6L18 6.5v6L13.5 17h-6L3 12.5v-6Z|M14.2 15.9l1.8-1.8 6 6-1.9 1.9Z|X:M6.4 8.4h8.2v2.2H6.4Z",
    sort: "M5.6 9H2l5-6.5L12 9H8.4v12H5.6Z|M15.6 15H12l5 6.5 5-6.5h-3.6V3h-2.8Z",
    filter: "M2 3h20l-7.5 9.5V22L9.5 19v-6.5Z",
    close: "M3.5 5.5l2-2L12 10l6.5-6.5 2 2L14 12l6.5 6.5-2 2L12 14l-6.5 6.5-2-2L10 12Z",
    back: "M2 12 10 4h3.6l-6.6 6.6H22v2.8H7L13.6 20H10Z",
    forward: "M22 12 14 4h-3.6l6.6 6.6H2v2.8h15L10.4 20H14Z",
    chevron: "M7 3h4.6l9 9-9 9H7l9-9Z",
    "chevron-l": "M17 3h-4.6l-9 9 9 9H17l-9-9Z",
    "chevron-u": "M3 17v-4.6l9-9 9 9V17l-9-9Z",
    "chevron-d": "M3 7v4.6l9 9 9-9V7l-9 9Z",
    "caret-u": "M12 6 20 16H4Z",
    "caret-d": "M12 18 4 8h16Z",
    play: "M5 2.5 21 12 5 21.5Z",
    pause: "M5 3h5v18H5Z|M14 3h5v18h-5Z",
    replay: "M9 3h6.5L21 8.5v7L15.5 21H9l-5.5-5.5V13h2.8v1.4L10.1 18.2h4.3l3.8-3.8V9.6l-3.8-3.8h-4.3L8.3 7.3l2.2 2.2H3V2l2.3 2.3Z",
    refresh: "M7.5 3H16l3.2 3.2L21.5 4v7.5H14l3.1-3.1-2.3-2.6H8.7L5.4 9.1 3.2 7.3Z|M16.5 21H8l-3.2-3.2L2.5 20v-7.5H10l-3.1 3.1 2.3 2.6h6.1l3.3-3.3 2.2 1.8Z",
    download: "M10.6 2h2.8v9.2H18L12 17.5 6 11.2h4.6Z|M2 14h2.8v4.2h14.4V14H22v7H2Z",
    upload: "M10.6 17.5h2.8V8.3H18L12 2 6 8.3h4.6Z|M2 14h2.8v4.2h14.4V14H22v7H2Z",
    check: "M1.5 12.5 4 10l5.5 5.5L20 5l2.5 2.5-13 13Z",
    lock: "M4 10h16v10l-2 2H6l-2-2Z|X:M10.9 13.5h2.2v5h-2.2Z|l:M7.5 10V6.2L10 3.6h4l2.5 2.6V10",
    unlock: "M4 10h16v10l-2 2H6l-2-2Z|X:M10.9 13.5h2.2v5h-2.2Z|l:M7.5 10V6.2L10 3.6h4l2.5 2.6V7",
    star: "M12 1 14.6 9.4 23 12l-8.4 2.6L12 23l-2.6-8.4L1 12l8.4-2.6Z",
    trophy: "M6 2.5h12v7.2L14.7 14H9.3L6 9.7Z|M10.6 13.5h2.8v4h-2.8Z|M6.5 18.5h11V22h-11Z|l:M6.5 5.2H3v4l3.3 2.8M17.5 5.2H21v4l-3.3 2.8|X:M12 5.2l1.1 2 2 1.1-2 1.1-1.1 2-1.1-2-2-1.1 2-1.1Z",
    record: "M1.5 6 7.5 10.5 12 2.5l4.5 8 6-4.5-2 14.5h-17Z|X:M5.2 16.2h13.6v1.8H5.2Z",
    "trend-up": "l:M2 18.5l6.5-6.5 4 4 7-7|M13.5 4H22v8.5Z",
    "trend-down": "l:M2 5.5 8.5 12l4-4 7 7|M13.5 20H22v-8.5Z",
    "trend-flat": "M2 10.6h13v2.8H2Z|M14 4.5 22 12l-8 7.5Z",
    timer: "M9 6h6l5 5v6l-4 4.5H8L4 17v-6Z|X:M10.9 9.5h2.2v6h-2.2Z|M8.5 1.5h7V4h-7Z|M17.6 4.6l1.7-1.7 2.8 2.8-1.7 1.7Z",
    crosshair: "M10.75 1.5h2.5V9h-2.5ZM10.75 15h2.5v7.5h-2.5ZM1.5 10.75H9v2.5H1.5ZM15 10.75h7.5v2.5H15Z|M10.75 10.75h2.5v2.5h-2.5Z",
    bot: "M6 4.5h12l2.5 2.5v5.5L18 15H6l-2.5-2.5V7Z|X:M7.5 8.2h3v3h-3ZM13.5 8.2h3v3h-3Z|M10.75 1h2.5v3h-2.5Z|M3 22.5v-3.2L6.2 16.5h11.6l3.2 2.8v3.2Z",
    headshot: "M2 2h7v2.5H4.5V9H2ZM15 2h7v7h-2.5V4.5H15ZM22 15v7h-7v-2.5h4.5V15ZM9 22H2v-7h2.5v4.5H9Z|M9.5 6.5h5L17 9v4.5L14.5 17h-5L7 13.5V9Z|X:M10.9 10.4h2.2v2.2h-2.2Z",
    accuracy: "M9.5 4.5h5L19.5 9.5v5L14.5 19.5h-5L4.5 14.5v-5ZM10.4 7.4 7.4 10.4v3.2l3 3h3.2l3-3v-3.2l-3-3Z|M10.9 1h2.2v4.5h-2.2ZM10.9 18.5h2.2V23h-2.2ZM1 10.9h4.5v2.2H1ZM18.5 10.9H23v2.2h-4.5Z|M10.9 10.9h2.2v2.2h-2.2Z",
    map: "M1.5 5 8.3 2.5v16.2L1.5 21.5Z|f:M9.4 2.5l5.2 2.4v16.6L9.4 19.1Z|M15.7 5.3l6.8-2.8v16.2L15.7 21.5Z",
    playlist: "M2 4h14v2.8H2ZM2 9.5h14v2.8H2ZM2 15h8v2.8H2Z|M13 13v9.5l9-4.75Z",
    "playlist-add": "M2 4h14v2.8H2ZM2 9.5h14v2.8H2ZM2 15h8v2.8H2Z|M16.6 12.5h2.8v3.6H23v2.8h-3.6v3.6h-2.8v-3.6H13v-2.8h3.6Z",
    plus: "M10.6 3h2.8v7.6H21v2.8h-7.6V21h-2.8v-7.6H3v-2.8h7.6Z",
    minus: "M3 10.6h18v2.8H3Z",
    edit: "M15 2 22 9 9.5 21.5H2.5v-7Z|x:M12.2 4.8l7 7",
    delete: "M2.5 4.5h19v2.8h-19Z|M9 1.5h6v3H9Z|M4.5 8.8h15L18 22H6Z|X:M9 11.5h2v7.5H9ZM13 11.5h2v7.5h-2Z",
    more: "M10.5 2.5h3v3h-3ZM10.5 10.5h3v3h-3ZM10.5 18.5h3v3h-3Z",
    grip: "M7.5 4h3v3h-3ZM13.5 4h3v3h-3ZM7.5 10.5h3v3h-3ZM13.5 10.5h3v3h-3ZM7.5 17h3v3h-3ZM13.5 17h3v3h-3Z",
    bookmark: "M5 1.5h14v21L12 17.5l-7 5ZM7.6 4.1v13.3l4.4-3.1 4.4 3.1V4.1Z|i:M7.6 4.1v13.3l4.4-3.1 4.4 3.1V4.1Z",
    tune: "M2 5h20v2.2H2ZM2 16.8h20V19H2Z|M12.5 2h4.5v8.2h-4.5ZM6.5 13.8H11V22H6.5Z",
    general: "M2 3.6h20v2.2H2ZM2 10.9h20v2.2H2ZM2 18.2h20v2.2H2Z|M14 1.5h4.5v5.4L17.1 8.3H14ZM4.5 8.8H9v5.4l-1.4 1.4H4.5ZM11 16.1h4.5v5.4l-1.4 1.4H11Z",
    stats: "M2 20h20v2.5H2Z|M3.5 12h4v6.5h-4ZM10 3h4v15.5h-4ZM16.5 8h4v10.5h-4Z",
    grid: "M2.5 2.5h8v6.5L9 10.5H2.5Z|M13.5 2.5h8v8h-6.5L13.5 9Z|M2.5 13.5H9l1.5 1.5v6.5h-8Z|M15 13.5h6.5v8h-8V15Z",
    bolt: "M14 1 3.5 14h7L9 23l11.5-14h-7.2Z",
    duel: "M1.5 3.5h3.6L11 12l-5.9 8.5H1.5L7.4 12Z|M22.5 3.5h-3.6L13 12l5.9 8.5h3.6L16.6 12Z",
    range: OCT + "M10 5.6h4l4.4 4.4v4L14 18.4h-4L5.6 14v-4Z|M10.6 8.6h2.8l2 2v2.8l-2 2h-2.8l-2-2v-2.8Z",
    blocks: "M2.5 10h8v11.5h-8Z|M13.5 2.5h8v19h-8Z",
    heart: "M12 22 1.5 11.5v-5L5.5 2.5h4L12 5l2.5-2.5h4l4 4v5ZM12 18.3l8-8V7.6L17.4 5h-1.9L12 8.6 8.5 5H6.6L4 7.6v2.7Z|i:M12 18.3l8-8V7.6L17.4 5h-1.9L12 8.6 8.5 5H6.6L4 7.6v2.7Z",
    fire: "M12 1 19.5 9v7.5L14.5 22h-5l-5-5.5V10L8.5 6l1.5 5.5Z|X:M12 12.5l2.6 3.4v2.4L13 20h-2l-1.6-1.7v-2.4Z",
    flag: "M3.5 2h2.8v20.5H3.5Z|M7.5 3H21l-3 5.2 3 5.3H7.5Z",
    calendar: "M2.5 4.5h19v17h-19Z|X:M5 10h3v3H5ZM10.5 10h3v3h-3ZM16 10h3v3h-3ZM5 15.5h3v3H5ZM10.5 15.5h3v3h-3Z|M6.5 1.5h2.8v4.5H6.5ZM14.7 1.5h2.8v4.5h-2.8Z|x:M2.5 7.5h19",
    layers: "M12 1.5 22.5 7.5 12 13.5 1.5 7.5Z|M1.5 12 4.1 10.6 12 15.1l7.9-4.5 2.6 1.4L12 18Z|f:M1.5 16.5 4.1 15.1 12 19.6l7.9-4.5 2.6 1.4L12 22.5Z",
    sparkle: "M10 1.5l2.4 6.6L19 10.5l-6.6 2.4L10 19.5l-2.4-6.6L1 10.5l6.6-2.4Z|M18 14.5l1.2 3.3 3.3 1.2-3.3 1.2L18 23.5l-1.2-3.3-3.3-1.2 3.3-1.2Z",
    exit: "M2.5 2.5H13v2.8H5.3v13.4H13v2.8H2.5Z|M8.5 10.6h7.5V6.5l6.5 5.5-6.5 5.5v-4.1H8.5Z",
    menu: "M2 4.2h20v2.8H2ZM2 10.6h20v2.8H2ZM2 17h20v2.8H2Z",
    list: "M8 4.6h14v2.8H8ZM8 10.6h14v2.8H8ZM8 16.6h14v2.8H8Z|M2 4.5h3.5V8H2ZM2 10.25h3.5v3.5H2ZM2 16.5h3.5V20H2Z",
    share: "M2.5 9H7v2.8H5.3v7.4h13.4v-7.4H17V9h4.5v13h-19Z|M10.6 16.5V8H7l5-6 5 6h-3.6v8.5Z",
    external: "M2.5 4.5H11v2.8H5.3v11.4h11.4V13h2.8v8.5h-17Z|M13 2h9v9L18.9 7.9 11.2 15.6l-2-2 7.7-7.7Z",
    hash: "M8.2 2h2.8L8.8 22H6ZM15.2 2H18l-2.2 20H13Z|M3 7.1h18.5v2.8H3ZM2.5 14.1H21v2.8H2.5Z",
    coffee: "M3 8h13.5v8.5L13 20.5H6.5L3 16.5Z|l:M16.5 9.7h3.2l1.5 1.6v2.3l-1.5 1.6h-3.2|M2 21h15v2H2Z|M7 1.5h2.2v4.5H7ZM11 1.5h2.2v4.5H11Z",
    // settings sub-tabs
    mouse: "M9 1.5h6L19.5 6v11.5L15 22.5H9l-4.5-5V6Z|x:M12 1.5V9M4.5 9.6h15|X:M11 4.4h2v3.4h-2Z",
    keyboard: "M3.5 4.5h17L23 7v10l-2.5 2.5h-17L1 17V7Z|X:M4.5 8.2h2.6v2.6H4.5ZM8.6 8.2h2.6v2.6H8.6ZM12.8 8.2h2.6v2.6h-2.6ZM16.9 8.2h2.6v2.6h-2.6ZM6.5 13.2h11v2.6h-11Z",
    video: "M1.5 3h21v14h-21ZM4 5.5v9h16v-9Z|f:M4 5.5h16v9H4Z|M10.6 17h2.8v2.5h-2.8Z|M6 19.5h12V22H6Z",
    audio: "M2 8.5h4.6L12.5 3v18l-5.9-5.5H2Z|l:M15.2 8.5 17 12l-1.8 3.5M18.8 5.5 21.6 12l-2.8 6.5",
    "audio-off": "M2 8.5h4.6L12.5 3v18l-5.9-5.5H2Z|l:M15 8.5l7 7M22 8.5l-7 7",
    visuals: "f:M6.5 2.5h11L22.5 8h-21Z|M1.5 9.6h21L12 22Z|X:M10.4 12.5h3.2L12 18Z",
    language: OCT + "|x:M12 2 8.2 8v8l3.8 6 3.8-6V8ZM2 12h20",
    // misc
    discord: "M8.6 3.8 9.7 5.6h4.6l1.1-1.8 4.2 1.4 2.9 10.4-4.8 3.6-1.6-2.5H7.9l-1.6 2.5-4.8-3.6L4.4 5.2Z|X:M8.6 9.3 10.4 10.3v2.7l-1.8 1-1.8-1v-2.7ZM15.4 9.3l1.8 1v2.7l-1.8 1-1.8-1v-2.7Z",
    info: OCT + "|X:M10.75 10.2h2.5v7.6h-2.5ZM10.75 5.8h2.5v2.6h-2.5Z",
    warning: "M12 1.5 23 21.5H1Z|X:M10.75 8.5h2.5v6.6h-2.5ZM10.75 16.6h2.5v2.5h-2.5Z",
    help: OCT + "|X:M8.5 6.4 9.9 5h4.6l1.6 1.6v2.9l-2.8 2.5v2h-2.5v-3.1l2.8-2.5V7.5H11L10.3 8.2Z|X:M10.8 15.8h2.5v2.5h-2.5Z",
    // weapon classes (kill-feed silhouettes, barrel to the right)
    sidearm: "M2.5 6.5h17v5h-6.8l-1.4 2H9.6L8 20H3.6l1.7-8.5H2.5Z|X:M9.8 11.5h1.6l-.6 1.4H9.4Z",
    smg: "M1.5 7.5h18l2.5 2.5v2.4H12.8l-1 2.6H9.2L8 20H4.6l1.2-5.1H4.4L3.8 12.4H1.5Z|M13.8 12.4h2.6V17h-2.6Z",
    shotgun: "M1 9h22v3.2H11.2l-1 1.6H7.8L5 19H1.5l1.7-5.2V12.2H1Z|f:M12.5 12.2h7v1.8h-7Z",
    rifle: "M1 9.2h14.6L17 6.6h2.4v2.6H23v3H16.8l-1 1.6h-2l-.5 5.2H9.8l.4-5.2H6.4L3.8 18H1.2l1-5.8H1Z",
    sniper: "M.5 10.6h23v2.9H11.8l-1.6 1.6H7.2L5 19.5H1.6l1.6-5H.5Z|M7.5 5.5h8v3H7.5Z|M9.6 8.5h1.5v2.1H9.6ZM12 8.5h1.5v2.1H12Z",
    machinegun: "M1 8h19.5L23 10.5v2.8H11.8l-1 1.6H8L6 20H2.6l1.6-5.1H1Z|M15.2 13.3h2.2l-1.6 7.2h-2.2ZM17.4 13.3h2.2l2 7.2h-2.2Z",
    shield: "M12 1.5 20.5 4.6v8L12 22.5 3.5 12.6v-8Z|x:M12 6v11.5",
    credits: "M12 1.5 21 6.7v10.6L12 22.5 3 17.3V6.7Z|X:M7.2 9.7l4.8-2.8 4.8 2.8v1.4H14.3l-2.3-1.4-2.3 1.4v1.8l2.3 1.4 2.3-1.4h2.5v1.4L12 17.1l-4.8-2.8Z",
    melee: "M6.5 13 18 1.5h4.5V6L11 17.5Z|M3.2 10.4 5.2 8.4 15.6 18.8 13.6 20.8Z|M4.1 17.1 6.9 19.9 3.4 23.4.6 20.6Z",
    // collection / misc
    buddy: "M10.25 1h3.5v3.5h-3.5Z|M11 4.5h2V7h-2Z|M12 7l7 4v7.5L12 22.5l-7-4V11Z|X:M8.8 13.2h2.2v2.2H8.8ZM13 13.2h2.2v2.2H13Z",
    inspect: "M12 1.5 21.5 7 12 12.5 2.5 7Z|M2.5 8.8l8.6 5v8.7L2.5 17.5Z|f:M21.5 8.8l-8.6 5v8.7l8.6-5Z",
    shuffle: "M1.5 5.5H7l9.5 10.4h2V12.5l4 4.8-4 4.8V18.7h-3.3L5.7 8.3H1.5Z|M1.5 15.7h4.2l2.6-2.9 1.9 2-3.2 3.7H1.5ZM12.3 9.2l3.2-3.7h3V2l4 4.8-4 4.8V8.3h-1.7l-2.6 2.9Z",
    equip: "M12 1 23 12 12 23 1 12Z|X:M6.8 12.2l2-2 2.2 2.2 4.2-4.2 2 2-6.2 6.2Z",
    user: "M8.8 1.5h6.4L17.5 4v5.8L15.2 12.5H8.8L6.5 9.8V4Z|M2.5 22.5v-4l3.5-4h12l3.5 4v4Z",
    eye: "M1 12 6.8 5.5h10.4L23 12l-5.8 6.5H6.8Z|X:M12 7.9 16.1 12 12 16.1 7.9 12Z|M12 10.3l1.7 1.7-1.7 1.7-1.7-1.7Z",
    "eye-off": "M1 12 6.8 5.5h10.4L23 12l-5.8 6.5H6.8Z|X:M12 7.9 16.1 12 12 16.1 7.9 12Z|X:M2.6 1.6h5L23.4 17.4v5Z|o:M3.6 1.6h3L22.4 17.4v3Z",
  };
  // part styles in the symbol; knock-outs (x/X) live in a per-icon mask
  const CLS = { "": "fill:currentColor;fill-rule:evenodd;stroke:none", l: "fill:none;stroke:currentColor;stroke-width:var(--vci-lw,2.6);stroke-linejoin:miter;stroke-linecap:butt;stroke-miterlimit:10",
    f: "fill:currentColor;fill-opacity:.42;stroke:none", i: "fill:var(--vci-fill,none);stroke:none" };
  const MA = { "": "fill='%23000' fill-rule='evenodd'", l: "fill='none' stroke='%23000' stroke-width='2.6' stroke-miterlimit='10'", f: "fill='%23000' fill-opacity='.42'" };
  const KN = { x: "fill:none;stroke:%K;stroke-width:1.8;stroke-linecap:butt;stroke-linejoin:miter", X: "fill:%K;stroke:none" };
  const parts = (spec) => spec.split("|").map((p) => (/^[lfixXo]:/.test(p) ? [p[0], p.slice(2)] : ["", p]));
  const NS = "http://www.w3.org/2000/svg";
  let symbols = "", vars = "";
  for (const [name, spec] of Object.entries(I)) {
    const ps = parts(spec);
    const knock = ps.filter(([c]) => c === "x" || c === "X"), draw = ps.filter(([c]) => !["x", "X", "o"].includes(c)), top = ps.filter(([c]) => c === "o");
    const kn = (q, col) => knock.map(([c, d]) => `<path d=${q}${d}${q} style=${q}${KN[c].replace("%K", col)}${q}/>`).join("");
    const body = draw.map(([c, d]) => `<path d="${d}" style="${CLS[c]}"/>`).join("");
    symbols += knock.length
      ? `<symbol id="vci-${name}" viewBox="0 0 24 24"><mask id="vcik-${name}" maskUnits="userSpaceOnUse" x="-2" y="-2" width="28" height="28"><rect x="-2" y="-2" width="28" height="28" fill="#fff"/>${kn('"', "#000")}</mask><g mask="url(#vcik-${name})">${body}</g>${top.map(([, d]) => `<path d="${d}" style="${CLS[""]}"/>`).join("")}</symbol>`
      : `<symbol id="vci-${name}" viewBox="0 0 24 24">${body}</symbol>`;
    const mb = draw.filter(([c]) => c !== "i").map(([c, d]) => `<path d='${d}' ${MA[c]}/>`).join("");
    const m = knock.length
      ? `<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><mask id='k' maskUnits='userSpaceOnUse' x='-2' y='-2' width='28' height='28'><rect x='-2' y='-2' width='28' height='28' fill='%23fff'/>${kn("'", "%23000")}</mask><g mask='url(%23k)'>${mb}</g>${top.map(([, d]) => `<path d='${d}' ${MA[""]}/>`).join("")}</svg>`
      : `<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'>${mb}</svg>`;
    vars += `--vci-m-${name}:url("data:image/svg+xml,${m.replace(/</g, "%3C").replace(/>/g, "%3E")}");`;
  }
  function mount() {
    if (document.getElementById("vci-sprite") || !document.body) return !!document.getElementById("vci-sprite");
    const box = document.createElement("div");
    box.innerHTML = `<svg id="vci-sprite" xmlns="${NS}" aria-hidden="true" focusable="false" style="position:absolute;width:0;height:0;overflow:hidden;pointer-events:none">${symbols}</svg>`;
    document.body.prepend(box.firstChild);
    const st = document.createElement("style");
    st.id = "vci-masks";
    st.textContent = `:root{${vars}}`;
    document.head.append(st);
    return true;
  }
  const html = (name, cls) => `<svg class="vci vci-${name}${cls ? " " + cls : ""}" viewBox="0 0 24 24" aria-hidden="true" focusable="false"><use href="#vci-${name}"/></svg>`;
  window.__vcIconHTML = html;
  window.__vcIcon = (name, cls) => {
    const t = document.createElement("template");
    t.innerHTML = html(name, cls);
    return t.content.firstChild;
  };
  window.__vcIconNames = Object.keys(I);
  if (!mount()) addEventListener("DOMContentLoaded", mount, { once: true });

  /* Adopt: icons in markup vc-ui doesn't build itself (openVaim's Vue bundle, the top bar, the Discord dock).
     Their <svg> keeps its node (Vue still owns it) and only gets our <use> inside; a lone glyph text becomes an icon.
     One combined query per batched page change; asleep while the pointer is locked (page-watch). */
  const SVG = [
    [".hall-search > svg", "search"], [".st-search > svg", "search"],
    [".st-tab[data-tab=general] > svg", "general"], [".st-tab[data-tab=controls] > svg", "keyboard"], [".st-tab[data-tab=crosshair] > svg", "crosshair"],
    [".st-tab[data-tab=video] > svg", "video"], [".st-tab[data-tab=audio] > svg", "audio"], [".st-tab[data-tab=range] > svg", "visuals"], [".st-tab[data-tab=language] > svg", "language"],
    [".es-bar-support > svg", "coffee"], [".es-bar > .es-bar-updates > svg", "download"],
    [".es-tools-menu > .es-bar-btn:nth-child(1) > svg", "mouse"], [".es-tools-menu > .es-bar-btn:nth-child(2) > svg", "layers"],
    [".es-discord-toggle-icon", "discord"], [".es-discord-toggle-arrow", "chevron"], [".es-discord-panel-head > svg", "discord"],
  ];
  const TXT = [[".es-discord-panel-action > span[aria-hidden]", "external"]];
  const sel = SVG.map(([s]) => `${s}:not([data-vci])`).join(",");
  const tsel = TXT.map(([s]) => `${s}:not([data-vci])`).join(",");
  function adopt() {
    if (!document.getElementById("vci-sprite")) mount();
    for (const s of document.querySelectorAll(sel)) {
      const name = SVG.find(([q]) => s.matches(q))?.[1];
      if (!name) continue;
      s.dataset.vci = name;
      for (const a of ["fill", "stroke", "stroke-width", "stroke-linecap", "stroke-linejoin", "width", "height"]) s.removeAttribute(a);
      s.setAttribute("viewBox", "0 0 24 24");
      s.classList.add("vci", `vci-${name}`);
      s.innerHTML = `<use href="#vci-${name}"/>`;
    }
    for (const t of document.querySelectorAll(tsel)) {
      const name = TXT.find(([q]) => t.matches(q))?.[1];
      if (!name) continue;
      t.dataset.vci = name;
      t.replaceChildren(window.__vcIcon(name));
    }
  }
  window.__vcIconAdopt = adopt;
  if (window.__aimWatchPage) {
    let queued = false;
    window.__aimWatchPage(() => {
      if (queued) return;
      queued = true;
      requestAnimationFrame(() => { queued = false; adopt(); });
    }, { childList: true, subtree: true });
  }
  adopt();
})();
