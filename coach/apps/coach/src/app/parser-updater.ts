/**
 * Parser pack auto-install, zero-touch first run): the newest published
 * `parser-*` release of this repo (release.yml: vrfkit.exe + vrfkit tools/ + embedded Python with
 * pyarrow) is downloaded, every file checked against parser-pack.json (SHA-256), unpacked to
 * <home>/parser/<tag>/ and pointed at by <home>/parser/pack.json. Downloads only; nothing is uploaded.
 * Drafts are never visible to Coach, so a pack only arrives once the canary has published it.
 */
import { spawn } from "node:child_process";
import { createHash } from "node:crypto";
import { createReadStream, existsSync } from "node:fs";
import { mkdir, readFile, rename, rm, writeFile } from "node:fs/promises";
import { join } from "node:path";
import { z } from "zod";
import type { Logger } from "../api/log.js";
import type { CoachPaths } from "../db/paths.js";

export const RELEASES_REPO = "Georgwav/vAim-Tools";

/** parser-pack.json as tools/canary writes it. */
export const ParserPackManifest = z.object({
  schemaVersion: z.literal(1),
  vrfkitVersion: z.string(),
  vrfkitSha256: z.string().regex(/^[0-9a-f]{64}$/),
  files: z.array(z.object({ path: z.string().min(1), sha256: z.string().regex(/^[0-9a-f]{64}$/) })).min(1),
});
export type ParserPackManifest = z.infer<typeof ParserPackManifest>;

const Release = z.object({
  tag_name: z.string(),
  draft: z.boolean(),
  assets: z.array(z.object({ name: z.string(), browser_download_url: z.string().url(), size: z.number() })),
});
const Installed = z.object({ tag: z.string() });

export interface ParserUpdaterOptions {
  paths: CoachPaths;
  log: Logger;
  fetch?: typeof fetch;
  repo?: string;
  /** Unzips `zip` into `dir`. Default: bsdtar, which ships with Windows 10+. */
  unzip?: (zip: string, dir: string) => Promise<void>;
}

export type ParserState = { status: "current"; tag: string } | { status: "waiting"; detail: string };

const TAG = /^parser-[\w.+-]+$/;
const safeRel = (p: string) => !p.split(/[\\/]/).some((s) => s === ".." || s === "") && !/^([a-zA-Z]:|[\\/])/.test(p);

async function sha256(path: string): Promise<string> {
  const h = createHash("sha256");
  for await (const chunk of createReadStream(path)) h.update(chunk as Buffer);
  return h.digest("hex");
}

/** Windows' own bsdtar reads zips; a GNU tar earlier on PATH (Git, MSYS) does not. */
const tarExe = () => {
  const sys = join(process.env["SystemRoot"] ?? "C:\\Windows", "System32", "tar.exe");
  return process.platform === "win32" && existsSync(sys) ? sys : "tar";
};

const bsdtar = (zip: string, dir: string) =>
  new Promise<void>((resolve, reject) => {
    const p = spawn(tarExe(), ["-xf", zip, "-C", dir], { stdio: "ignore", windowsHide: true });
    p.once("error", reject);
    p.once("exit", (code) => (code === 0 ? resolve() : reject(new Error(`tar exited ${code}`))));
  });

export class ParserUpdater {
  private readonly dir: string;
  private readonly fetchFn: typeof fetch;
  constructor(private readonly o: ParserUpdaterOptions) {
    this.dir = join(o.paths.home, "parser");
    this.fetchFn = o.fetch ?? fetch;
  }

  /** Tag of the pack Coach installed, or null (none, or a hand-made pack.json). */
  async installed(): Promise<string | null> {
    try {
      return Installed.parse(JSON.parse(await readFile(join(this.dir, "installed.json"), "utf8"))).tag;
    } catch {
      return null;
    }
  }

  /**
   * Installs the newest published pack if it differs from the installed one. Never throws.
   * A hand-made pack.json (no installed.json) is left alone.
   */
  async ensure(): Promise<ParserState> {
    try {
      const current = await this.installed();
      if (!current && existsSync(join(this.dir, "pack.json"))) return { status: "current", tag: "local" };
      const latest = await this.latest();
      if (!latest) {
        if (current) return { status: "current", tag: current };
        // Replays stay "waiting_for_parser" and are analysed as soon as a pack arrives (next start or "Update all").
        this.o.log.info("no parser pack published yet; replays wait for one", { repo: this.o.repo ?? RELEASES_REPO });
        return { status: "waiting", detail: "no parser pack published yet" };
      }
      if (latest.tag_name === current) return { status: "current", tag: current };
      await this.install(latest);
      return { status: "current", tag: latest.tag_name };
    } catch (e) {
      const detail = e instanceof Error ? e.message : String(e);
      this.o.log.warn("parser pack update failed", { error: detail.slice(0, 500) });
      const current = await this.installed();
      return current ? { status: "current", tag: current } : { status: "waiting", detail };
    }
  }

  private async latest(): Promise<z.infer<typeof Release> | null> {
    const res = await this.fetchFn(`https://api.github.com/repos/${this.o.repo ?? RELEASES_REPO}/releases?per_page=30`, {
      headers: { accept: "application/vnd.github+json", "user-agent": "vaim-coach" },
      signal: AbortSignal.timeout(15_000),
    });
    if (!res.ok) throw new Error(`GitHub releases: HTTP ${res.status}`);
    const list = z.array(Release).parse(await res.json());
    return list.find((r) => !r.draft && TAG.test(r.tag_name)) ?? null;
  }

  private async download(url: string, file: string): Promise<void> {
    const res = await this.fetchFn(url, { headers: { "user-agent": "vaim-coach" }, signal: AbortSignal.timeout(300_000) });
    if (!res.ok) throw new Error(`download ${url}: HTTP ${res.status}`);
    await writeFile(file, Buffer.from(await res.arrayBuffer()));
  }

  private async install(rel: z.infer<typeof Release>): Promise<void> {
    const tag = rel.tag_name;
    const zip = rel.assets.find((a) => /^vaim-parser-pack-.*\.zip$/.test(a.name));
    const man = rel.assets.find((a) => a.name === "parser-pack.json");
    if (!zip || !man) throw new Error(`${tag}: release lacks the pack zip or parser-pack.json`);

    await mkdir(this.dir, { recursive: true });
    const work = join(this.dir, `${tag}.partial`);
    await rm(work, { recursive: true, force: true });
    await mkdir(work, { recursive: true });
    const zipFile = join(this.dir, `${tag}.zip`);
    try {
      await this.download(zip.browser_download_url, zipFile);
      const manifestFile = join(work, "parser-pack.json");
      await this.download(man.browser_download_url, manifestFile);
      const manifest = ParserPackManifest.parse(JSON.parse(await readFile(manifestFile, "utf8")));
      await (this.o.unzip ?? bsdtar)(zipFile, work);

      // Every file must match before the pack is used.
      for (const f of manifest.files) {
        if (!safeRel(f.path)) throw new Error(`${tag}: unsafe path in manifest: ${f.path}`);
        const p = join(work, ...f.path.split("/"));
        if (!existsSync(p)) throw new Error(`${tag}: missing ${f.path}`);
        if ((await sha256(p)) !== f.sha256) throw new Error(`${tag}: SHA-256 mismatch for ${f.path}`);
      }
      const exeHash = manifest.files.find((f) => f.path === "vrfkit.exe")?.sha256;
      if (exeHash !== manifest.vrfkitSha256) throw new Error(`${tag}: vrfkit.exe hash does not match the manifest`);
      if (!existsSync(join(work, "pack.json"))) throw new Error(`${tag}: no pack.json in the pack`);

      const final = join(this.dir, tag);
      await rm(final, { recursive: true, force: true });
      await rename(work, final);
      // pack.json inside the pack uses "./" paths relative to itself; the top-level one points into <tag>/.
      const inner = JSON.parse(await readFile(join(final, "pack.json"), "utf8")) as Record<string, unknown>;
      const into = (v: unknown) => (typeof v === "string" && /^\.\.?[\\/]/.test(v) ? `./${tag}/${v.replace(/^\.[\\/]/, "")}` : v);
      const top = { ...inner, vrfkit_exe: into(inner["vrfkit_exe"]), python_exe: into(inner["python_exe"]), tools_dir: into(inner["tools_dir"]) };
      await writeFile(join(this.dir, "pack.json.tmp"), JSON.stringify(top, null, 2));
      await rename(join(this.dir, "pack.json.tmp"), join(this.dir, "pack.json"));
      await writeFile(join(this.dir, "installed.json"), JSON.stringify({ tag }));
      this.o.log.info("parser pack installed", { tag, vrfkit: manifest.vrfkitVersion, files: manifest.files.length });
    } finally {
      await rm(zipFile, { force: true });
      await rm(work, { recursive: true, force: true });
    }
  }
}
