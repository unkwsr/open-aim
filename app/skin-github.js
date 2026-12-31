// Read a single snapshot. No Git client, credentials, release assets, or renderer-provided URLs.
"use strict";
const { releaseSource } = require("./update-release-source.cjs");
const { check, validID, safePath, safeDir, blobHash, header } = require("./skin-files.js");
const oid = s => typeof s === "string" && /^[0-9a-f]{40}$/.test(s);
const mib = 1024 * 1024;

async function fetchBytes(url, limit, signal, fetchImpl, onBytes, tries = 0) {
  const response = await fetchImpl(url, {
    signal, redirect:"error", cache:"no-store", credentials:"omit",
    headers:{ "User-Agent":"openVaim-skin-sync" }
  });
  // Content-Length measures the encoded response. Tiny files can grow under gzip.
  // The stream below is decoded by fetch and always bounded by the Git file size.
  // download-all-v1: thousands of files in a row can make GitHub ask for a pause. Wait as long as it says (at most 30 s), then try again.
  if ([429,503].includes(response.status) && tries < 4) {
    await response.body?.cancel();
    const wanted = Number(response.headers.get("retry-after")) || 3 * 2 ** tries;
    await new Promise(r => setTimeout(r, Math.min(30, wanted) * 1000));
    signal.throwIfAborted();
    return fetchBytes(url, limit, signal, fetchImpl, onBytes, tries + 1);
  }
  if (response.status !== 200 || response.redirected || !response.body ||
      (!response.headers.get("content-encoding") && Number(response.headers.get("content-length")) > limit)) {
    await response.body?.cancel();
    throw Error("Unexpected skin response (HTTP " + response.status + ")");
  }
  const data = Buffer.allocUnsafe(limit);
  let pos = 0;
  for await (const chunk of response.body) {
    signal.throwIfAborted();
    check(pos + chunk.length <= limit, "Download exceeds declared size");
    data.set(chunk, pos);
    pos += chunk.length;
    onBytes?.(chunk.length);
  }
  return data.subarray(0, pos);
}
function parseTree(doc, reject = error => { throw error; }) {
  check(doc.truncated === false && Array.isArray(doc.tree) && oid(doc.sha), "Incomplete GitHub skin tree");
  const skins = new Map();
  for (const entry of doc.tree) {
    const name = entry?.path;
    check(typeof name === "string" && oid(entry.sha), "Invalid tree entry");
    if (name.includes("/") || entry.type === "blob") continue;
    check(validID(name) && entry.type === "tree" && entry.mode === "040000" &&
      !skins.has(name) && skins.size < 4096, "Invalid CustomSkins directory");
    skins.set(name,{id:name, tree:entry.sha, files:[], bytes:0});
  }
  for (const entry of doc.tree) {
    const sep = entry.path.indexOf("/");
    if (sep < 0) continue;
    const skin = skins.get(entry.path.slice(0,sep)), rel = entry.path.slice(sep+1);
    check(skin && rel, "Invalid skin root");
    if (entry.type === "tree") {
      check(entry.mode === "040000" && safeDir(rel), "Invalid subdirectory");
      continue;
    }
    check(entry.type === "blob" && entry.mode === "100644" && safePath(rel) &&
      Number.isSafeInteger(entry.size) && entry.size > 0, "Invalid skin file: " + entry.path);
    skin.files.push({rel, oid:entry.sha, bytes:entry.size});
    skin.bytes += entry.size;
  }
  for (const skin of skins.values()) {
    try {
      header(skin.files.map(f => [f.rel, f.bytes]));
      check(skin.files.some(f => f.rel === "manifest.json" && f.bytes <= 262144) &&
        skin.files.some(f => f.rel === "viewmodel/" + skin.id + ".pack"), "Missing required files");
    } catch (error) {
      skins.delete(skin.id);
      reject(Error(skin.id + ": " + error.message));
    }
  }
  return [...skins.values()];
}
// Only the test harness passes a different repository or branch. The installed app uses its build metadata.
async function snapshot({ repository, branch = "main", signal, fetchImpl, reject }) {
  const repo = new URL(releaseSource(repository).page).pathname.split("/").slice(1,3).join("/");
  check(/^[\w.-]+\/[\w.-]+$/.test(repo) && /^[\w./-]{1,180}$/.test(branch), "Invalid skin source");
  const api = "https://api.github.com/repos/" + repo + "/";
  const timeout = AbortSignal.any([signal, AbortSignal.timeout(7000)]);
  async function json(route, limit) {
    return JSON.parse((await fetchBytes(api+route, limit, timeout, fetchImpl)).toString("utf8"));
  }
  // Last commit affecting the folder. An empty history is normal before the first skin PR.
  const commits = await json("commits?sha=" + encodeURIComponent(branch) + "&path=CustomSkins&per_page=1", 512*1024);
  check(Array.isArray(commits) && commits.length <= 1, "Invalid skin commit response");
  if (!commits.length) return {repo, branch, rows:[]};
  const commit = commits[0].sha;
  check(oid(commit), "Invalid skin commit");
  const rows = parseTree(await json("git/trees/" + commit + ":CustomSkins?recursive=1", 32*mib), reject);
  const prefix = "https://raw.githubusercontent.com/" + repo + "/" + commit + "/CustomSkins/";
  async function read(id, file, transfer, onBytes) {
    check(validID(id) && safePath(file.rel), "Invalid file path");
    const data = await fetchBytes(prefix+id+"/"+file.rel, file.bytes,
      AbortSignal.any([transfer, AbortSignal.timeout(90000)]), fetchImpl, onBytes);
    check(data.length === file.bytes && blobHash(data.length).update(data).digest("hex") === file.oid,
      "Git blob checksum mismatch: " + file.rel);
    return data;
  }
  return {repo,branch,commit,rows,read};
}
module.exports = { snapshot, parseTree };
