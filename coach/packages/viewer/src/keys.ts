export type ViewerAction =
  | { kind: "prev" }
  | { kind: "next" }
  | { kind: "toggle" }
  | { kind: "loop" }
  | { kind: "speed"; index: number }
  | { kind: "seek"; deltaMs: number };

/** Keyboard map: J/K prev/next clip, Space play, L loop, 1-3 speed, ←/→ ±1 s. */
export function keyAction(key: string): ViewerAction | null {
  switch (key) {
    case "j":
    case "J":
      return { kind: "prev" };
    case "k":
    case "K":
      return { kind: "next" };
    case " ":
      return { kind: "toggle" };
    case "l":
    case "L":
      return { kind: "loop" };
    case "1":
    case "2":
    case "3":
      return { kind: "speed", index: Number(key) - 1 };
    case "ArrowLeft":
      return { kind: "seek", deltaMs: -1000 };
    case "ArrowRight":
      return { kind: "seek", deltaMs: 1000 };
    default:
      return null;
  }
}
