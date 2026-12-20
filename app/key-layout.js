// key-layout-v1 (19 Dec 2026, user: AZERTY players): keybinds are saved by key position ("KeyW" is the same
// spot on every keyboard). This keeps the name printed on each key for the player's own layout (Z there on AZERTY), for
// the labels in Settings and the agent picker, and the way back (letter -> position) for the VALORANT settings import.
(() => {
  if (!navigator.keyboard?.getLayoutMap) return;
  const read = async () => {
    const names = {}, codes = {};
    for (const [code, char] of await navigator.keyboard.getLayoutMap()) {
      // Digits keep their number (AZERTY prints & é " there, VALORANT says 1 2 3 too); only Latin names are shown.
      if (/^Digit|^Numpad/.test(code) || !char || char.length !== 1 || char.charCodeAt(0) >= 0x250) continue;
      names[code] = char.toUpperCase();
      if (!code.startsWith("Intl")) codes[char.toUpperCase()] = code; // US keyboards print \\ on two positions
      else codes[char.toUpperCase()] ??= code;
    }
    window.__aimKeyNames = names;
    window.__aimKeyCodes = codes;
  };
  const update = () => read().catch(() => {});
  update();
  addEventListener("focus", update); // the player may have switched layout
})();
