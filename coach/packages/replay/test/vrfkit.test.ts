import { chmod, mkdir, mkdtemp, readdir, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterAll, beforeAll, describe, expect, it } from "vitest";
import { runChild } from "../src/vrfkit/child.js";
import { exportReplay, sha256File } from "../src/vrfkit/runner.js";

const node = process.execPath;
const posix = process.platform !== "win32";

describe("runChild", () => {
  it("returns exit code and output", async () => {
    const r = await runChild(node, ["-e", "console.log('hi'); console.error('oops'); process.exit(3)"], { timeoutMs: 10_000 });
    expect(r).toMatchObject({ code: 3, timedOut: false, memoryExceeded: false });
    expect(r.stdout.trim()).toBe("hi");
    expect(r.stderr.trim()).toBe("oops");
  });

  it("kills on timeout", async () => {
    const r = await runChild(node, ["-e", "setInterval(() => {}, 1000)"], { timeoutMs: 300 });
    expect(r.timedOut).toBe(true);
    expect(r.durationMs).toBeLessThan(5000);
  });

  it("kills over the memory cap", async () => {
    const r = await runChild(node, ["-e", "setInterval(() => {}, 1000)"], {
      timeoutMs: 10_000,
      maxRssMb: 100,
      rssProbe: async () => 500,
      pollMs: 50,
    });
    expect(r.memoryExceeded).toBe(true);
    expect(r.timedOut).toBe(false);
  });

  it("reports a missing executable instead of throwing", async () => {
    const r = await runChild(join(tmpdir(), "does-not-exist.exe"), [], { timeoutMs: 1000 });
    expect(r.code).toBeNull();
    expect(r.stderr).toMatch(/spawn error/);
  });
});

describe("exportReplay", () => {
  let dir: string;
  let vrfkit: string;
  let python: string;
  beforeAll(async () => {
    dir = await mkdtemp(join(tmpdir(), "replay-vrfkit-"));
    // Fake vrfkit: "unsupported" in the replay name → vrfkit's unsupported-branch error, else a minimal export.
    vrfkit = join(dir, "vrfkit");
    await writeFile(
      vrfkit,
      `#!/bin/sh\ncase "$2" in *unsupported*) echo "error: unsupported branch: release-99.01 has no transform" >&2; exit 1;; esac\n` +
        `echo '{}' > "$4/manifest.json"\n`,
    );
    python = join(dir, "python");
    // Fake python: argv = -I -c <boot> <script> --export <dir> --out <file>; writes the last arg.
    await writeFile(python, `#!/bin/sh\nfor a; do last="$a"; done\necho '{}' > "$last"\n`);
    await chmod(vrfkit, 0o755);
    await chmod(python, 0o755);
  });
  afterAll(() => rm(dir, { recursive: true, force: true }));

  const pack = async () => ({ vrfkit_exe: vrfkit, vrfkit_sha256: await sha256File(vrfkit), python_exe: python, tools_dir: dir });

  it("refuses a vrfkit whose SHA-256 does not match", async () => {
    const r = await exportReplay({ vrfPath: "x.vrf", outDir: join(dir, "o1"), pack: { ...(await pack()), vrfkit_sha256: "0".repeat(64) } });
    expect(r).toMatchObject({ status: "failed", step: "sha256" });
  });

  it("rejects an invalid parser pack", async () => {
    const r = await exportReplay({ vrfPath: "x.vrf", outDir: join(dir, "o2"), pack: { ...(await pack()), vrfkit_sha256: "nope" } });
    expect(r).toMatchObject({ status: "failed", step: "parser-pack" });
  });

  it("refuses a non-empty output directory", async () => {
    const out = join(dir, "o3");
    await mkdir(out);
    await writeFile(join(out, "keep.txt"), "x");
    const r = await exportReplay({ vrfPath: "x.vrf", outDir: out, pack: await pack() });
    expect(r).toMatchObject({ status: "failed", step: "export" });
  });

  it.skipIf(!posix)("queues a replay from an unsupported build as waiting_for_parser", async () => {
    const r = await exportReplay({ vrfPath: "unsupported.vrf", outDir: join(dir, "o4"), pack: await pack() });
    expect(r.status).toBe("waiting_for_parser");
  });

  it.skipIf(!posix)("exports and runs every derived tool", async () => {
    const out = join(dir, "o5");
    const r = await exportReplay({ vrfPath: "ok.vrf", outDir: out, pack: await pack() });
    expect(r.status).toBe("ok");
    expect((await readdir(out)).sort()).toEqual(
      ["damage_events.parquet", "gunfight_state.json", "manifest.json", "player_profiles.json", "rounds.parquet"].sort(),
    );
  });
});
