import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { DEFAULT_CONFIG, type PageToCoach } from "@vaim-coach/contracts";
import { afterEach, describe, expect, it } from "vitest";
import { createServices, loadConfig, loadIdentity, loadParserPack, saveIdentity, type PageChannel } from "../src/app/index.js";
import { resolvePaths } from "../src/db/paths.js";
import { detectMe, pickMe } from "../src/app/identity-detect.js";
import { ParserUpdater } from "../src/app/parser-updater.js";
import { createHash } from "node:crypto";

const roots: string[] = [];
const tmpPaths = () => {
  const root = mkdtempSync(join(tmpdir(), "coach-app-"));
  roots.push(root);
  return resolvePaths({ VAIM_COACH_HOME: join(root, "VaimCoach"), VAIM_DEMOS_DIR: join(root, "Demos") });
};
afterEach(() => roots.splice(0).forEach((r) => rmSync(r, { recursive: true, force: true })));

describe("Coach settings files", () => {
  it("falls back to defaults and never throws on broken files", async () => {
    const p = tmpPaths();
    expect(await loadConfig(p)).toEqual(DEFAULT_CONFIG);
    expect(await loadIdentity(p)).toEqual({ meSubject: null });
    expect(await loadParserPack(p, undefined, {})).toBeNull();
    mkdirSync(p.home, { recursive: true });
    writeFileSync(p.config, "{ nope");
    writeFileSync(join(p.home, "identity.json"), '{"meSubject": 5}');
    const errors: string[] = [];
    const log = { info() {}, warn() {}, error: (m: string) => void errors.push(m) };
    expect(await loadConfig(p, log)).toEqual(DEFAULT_CONFIG);
    expect(await loadIdentity(p, log)).toEqual({ meSubject: null });
    expect(errors).toHaveLength(2);
  });

  it("round-trips the PUUID and resolves ./ paths in the parser pack", async () => {
    const p = tmpPaths();
    await saveIdentity(p, { meSubject: "puuid-0000-1111" });
    expect((await loadIdentity(p)).meSubject).toBe("puuid-0000-1111");
    mkdirSync(join(p.home, "parser"), { recursive: true });
    writeFileSync(
      join(p.home, "parser", "pack.json"),
      JSON.stringify({ vrfkit_exe: "./vrfkit.exe", vrfkit_sha256: "a".repeat(64), python_exe: "python", tools_dir: "./tools" }),
    );
    const pack = await loadParserPack(p, undefined, {});
    expect(pack?.vrfkit_exe).toBe(join(p.home, "parser", "vrfkit.exe"));
    expect(pack?.tools_dir).toBe(join(p.home, "parser", "tools"));
    expect(pack?.python_exe).toBe("python");
  });
});

describe("Coach services", () => {
  const channel = (features: Record<string, { ok: boolean; detail: string }>, attached = true): PageChannel => ({
    attached: () => attached,
    features: () => features,
    request: async () => ({ v: 1, id: "x", type: "ack", ok: true, error: null }) as Extract<PageToCoach, { type: "ack" }>,
    post: async () => 1,
    onMessage: () => () => {},
  });
  const svc = (c: PageChannel) => createServices({ channel: c, config: () => DEFAULT_CONFIG, analyze: async () => {}, db: () => null });

  it("degrades with UnavailableError when openVaim is detached or a probe failed", async () => {
    await expect(svc(channel({}, false)).startPlaylist("abcd1234")).rejects.toMatchObject({ name: "UnavailableError" });
    await expect(svc(channel({ playlistStart: { ok: false, detail: "missing" } })).startPlaylist("abcd1234")).rejects.toThrow(/playlistStart is unavailable: missing/);
  });

  it("refuses to write anything that is not ours before it reaches the page", async () => {
    const s = svc(channel({ playlistsWrite: { ok: true, detail: "ok" } }));
    await expect(s.writePlaylist({ id: "pl-1", name: "My playlist", items: [{ code: "abcd1234", rounds: 1 }], opts: {} } as never)).rejects.toThrow();
  });
});

describe("zero-touch identity", () => {
  const A = "0a1b2c3d-1111-4222-8333-444455556666";
  const B = "9f8e7d6c-aaaa-4bbb-8ccc-ddddeeeeffff";
  const C = "12345678-abcd-4ef0-9abc-0123456789ab";
  const saved = () => {
    const root = mkdtempSync(join(tmpdir(), "coach-valo-"));
    roots.push(root);
    mkdirSync(join(root, "Demos"));
    return root;
  };

  it("uses the VALORANT Config folder of the account that played on this PC", async () => {
    const root = saved();
    mkdirSync(join(root, "Config", `${A.toUpperCase()}-eu`), { recursive: true });
    mkdirSync(join(root, "Config", "Windows"), { recursive: true });
    mkdirSync(join(root, "Config", `${C}-na`), { recursive: true }); // another account, not in this match
    expect(await detectMe([B, A], join(root, "Demos"))).toEqual({ subject: A, via: "config" });
  });

  it("falls back to VALORANT's logs, only with a clear leader", async () => {
    const root = saved();
    mkdirSync(join(root, "Logs"));
    writeFileSync(join(root, "Logs", "ShooterGame.log"), `${A} ${A} ${A} ${A} ${B} x ${C}`);
    expect(await detectMe([A, B], join(root, "Demos"))).toEqual({ subject: A, via: "logs" });
    writeFileSync(join(root, "Logs", "ShooterGame.log"), `${A} ${A} ${B} ${B} ${B}`);
    expect(await detectMe([A, B], join(root, "Demos"))).toEqual({ subject: null, via: null });
  });

  it("never picks someone who is not in the match", () => {
    expect(pickMe([A, B], [C], new Map([[C, 50]]))).toBeNull();
    expect(pickMe([A, B], [A, B], new Map([[B, 9], [A, 1]]))).toBe(B);
  });
});

describe("parser pack auto-install", () => {
  const sha = (s: string) => createHash("sha256").update(s).digest("hex");
  const files: Record<string, string> = {
    "vrfkit.exe": "exe-bytes",
    "tools/extract_rounds.py": "print(1)",
    "python/python.exe": "py",
    "pack.json": JSON.stringify({ vrfkit_exe: "./vrfkit.exe", vrfkit_sha256: sha("exe-bytes"), python_exe: "./python/python.exe", tools_dir: "./tools" }),
  };
  const manifest = (over: Record<string, string> = {}) => ({
    schemaVersion: 1,
    vrfkitVersion: "v0.9.0",
    vrfkitSha256: sha("exe-bytes"),
    files: Object.entries(files).map(([path, body]) => ({ path, sha256: over[path] ?? sha(body) })),
  });
  const setup = (man: unknown, releases: unknown[]) => {
    const p = tmpPaths();
    const fetchFn = (async (url: string) => {
      const body = url.includes("/releases?") ? releases : url.endsWith("parser-pack.json") ? man : "zip";
      return new Response(typeof body === "string" ? body : JSON.stringify(body), { status: 200 });
    }) as typeof fetch;
    const unzip = async (_zip: string, dir: string) => {
      for (const [rel, body] of Object.entries(files)) {
        mkdirSync(join(dir, rel, ".."), { recursive: true });
        writeFileSync(join(dir, rel), body);
      }
    };
    return { p, up: new ParserUpdater({ paths: p, log: { info() {}, warn() {}, error() {} }, fetch: fetchFn, unzip }) };
  };
  const rel = (tag: string, draft = false) => ({
    tag_name: tag,
    draft,
    assets: [
      { name: `vaim-parser-pack-${tag.slice(7)}.zip`, browser_download_url: `https://example.test/${tag}.zip`, size: 3 },
      { name: "parser-pack.json", browser_download_url: `https://example.test/${tag}/parser-pack.json`, size: 3 },
    ],
  });

  it("installs the newest published pack, verified, and Coach can load it", async () => {
    const { p, up } = setup(manifest(), [rel("parser-v0.9.1", true), rel("v1.0.0"), rel("parser-v0.9.0")]);
    expect(await up.ensure()).toEqual({ status: "current", tag: "parser-v0.9.0" });
    const pack = await loadParserPack(p, undefined, {});
    expect(pack?.vrfkit_exe).toBe(join(p.home, "parser", "parser-v0.9.0", "vrfkit.exe"));
    expect(pack?.python_exe).toBe(join(p.home, "parser", "parser-v0.9.0", "python", "python.exe"));
    expect(await up.ensure()).toEqual({ status: "current", tag: "parser-v0.9.0" });
  });

  it("refuses a pack whose files don't match the manifest and keeps waiting", async () => {
    const { p, up } = setup(manifest({ "tools/extract_rounds.py": "0".repeat(64) }), [rel("parser-v0.9.0")]);
    expect(await up.ensure()).toMatchObject({ status: "waiting", detail: expect.stringMatching(/SHA-256 mismatch/) });
    expect(await loadParserPack(p, undefined, {})).toBeNull();
  });

  it("waits when nothing is published", async () => {
    const { up } = setup(manifest(), [rel("parser-v0.9.0", true)]);
    expect(await up.ensure()).toMatchObject({ status: "waiting" });
  });
});
