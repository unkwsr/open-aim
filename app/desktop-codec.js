// aim-core-v1 (22 Dec 2026): Electron's IPC copies values with structured clone; plain JSON would lose typed arrays,
// undefined, NaN/Infinity, dates and maps. Used by core-link.js (Node) and inside the page (desktop-bridge.js).
(function (root, make) {
  if (typeof module === "object" && module.exports) module.exports = make(); else root.__aimCodec = make();
})(typeof globalThis === "object" ? globalThis : this, function () {
  const TAG = "$aim";
  const TYPES = { Uint8Array, Int8Array, Uint8ClampedArray, Uint16Array, Int16Array, Uint32Array, Int32Array, Float32Array, Float64Array };
  const toB64 = (u8) => {
    if (typeof Buffer !== "undefined") return Buffer.from(u8.buffer, u8.byteOffset, u8.byteLength).toString("base64");
    let s = "";
    for (let i = 0; i < u8.length; i += 0x8000) s += String.fromCharCode.apply(null, u8.subarray(i, i + 0x8000));
    return btoa(s);
  };
  const fromB64 = (text) => {
    // A fresh, exactly sized buffer: Buffer.from() may share a pooled one, which breaks typed array alignment.
    if (typeof Buffer !== "undefined") return Uint8Array.from(Buffer.from(text, "base64"));
    const s = atob(text), out = new Uint8Array(s.length);
    for (let i = 0; i < s.length; i++) out[i] = s.charCodeAt(i);
    return out;
  };
  const tag = (type, value) => ({ [TAG]: type, v: value });
  function encode(value, open = new Set()) {
    if (value === null || typeof value === "string" || typeof value === "boolean") return value;
    if (typeof value === "number") return Number.isFinite(value) && !Object.is(value, -0) ? value : tag("num", Object.is(value, -0) ? "-0" : String(value));
    if (value === undefined) return tag("undef");
    if (typeof value === "bigint") return tag("big", String(value));
    if (typeof value !== "object") throw new Error("An object could not be cloned.");
    if (value instanceof Date) return tag("date", encode(value.getTime()));
    if (value instanceof ArrayBuffer) return tag("buf", toB64(new Uint8Array(value)));
    if (ArrayBuffer.isView(value)) {
      // Node's Buffer arrives as a Uint8Array, as in Electron.
      const name = Object.keys(TYPES).find((n) => value instanceof TYPES[n]);
      if (!name) throw new Error("An object could not be cloned.");
      return { [TAG]: "bin", k: name, v: toB64(new Uint8Array(value.buffer, value.byteOffset, value.byteLength)) };
    }
    if (open.has(value)) throw new Error("An object could not be cloned.");
    open.add(value);
    let out;
    if (Array.isArray(value)) out = Array.from(value, (x) => encode(x, open));
    else if (value instanceof Map) out = tag("map", [...value].map(([k, x]) => [encode(k, open), encode(x, open)]));
    else if (value instanceof Set) out = tag("set", [...value].map((x) => encode(x, open)));
    else if (value instanceof Error) out = tag("error", { name: value.name, message: value.message });
    else {
      const pairs = Object.keys(value).map((k) => [k, encode(value[k], open)]);
      // Pairs keep a key that looks like our own tag, or "__proto__", from being misread.
      out = pairs.some(([k]) => k === TAG || k === "__proto__") ? tag("obj", pairs) : Object.fromEntries(pairs);
    }
    open.delete(value);
    return out;
  }
  function decode(value) {
    if (value === null || typeof value !== "object") return value;
    if (Array.isArray(value)) return value.map(decode);
    switch (value[TAG]) {
      case undefined: {
        const out = {};
        for (const k of Object.keys(value)) out[k] = decode(value[k]);
        return out;
      }
      case "undef": return undefined;
      case "num": return Number(value.v);
      case "big": return BigInt(value.v);
      case "date": return new Date(decode(value.v));
      case "buf": return fromB64(value.v).buffer;
      case "bin": {
        const bytes = fromB64(value.v);
        if (!Object.hasOwn(TYPES, value.k)) throw new Error("Unknown binary type.");
        return new TYPES[value.k](bytes.buffer);
      }
      case "map": return new Map(value.v.map(([k, x]) => [decode(k), decode(x)]));
      case "set": return new Set(value.v.map(decode));
      case "error": return Object.assign(new Error(value.v.message), { name: value.v.name });
      case "obj": {
        const out = {};
        for (const [k, x] of value.v) Object.defineProperty(out, k, { value: decode(x), enumerable: true, writable: true, configurable: true });
        return out;
      }
      default: throw new Error("Unknown value type.");
    }
  }
  return { encode, decode };
});
