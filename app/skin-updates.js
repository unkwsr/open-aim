// Startup updates installed folders only. Collection uses the same pinned GitHub snapshot.
"use strict";
const fs = require("node:fs");
const path = require("node:path");
const crypto = require("node:crypto");
const { MAX_SKINS, scan, validateIdentity, validateThumbnail } = require("./custom-skins.js");
const { snapshot } = require("./skin-github.js");
const { check, readTree, validID, version, validateManifests, receipt } = require("./skin-files.js");

function stat(p) {
  return fs.lstatSync(p, { throwIfNoEntry: false });
}
function directory(p) {
  if (!stat(p)) fs.mkdirSync(p);
  const s = stat(p);
  check(s.isDirectory() && !s.isSymbolicLink(), "Unsafe skin directory");
  return p;
}
function smallFile(p, limit = 4096) {
  const s = stat(p);
  check(s?.isFile() && !s.isSymbolicLink() && s.size <= limit, "Invalid file: " + path.basename(p));
  return fs.readFileSync(p);
}
function owned(dir, owner) {
  try {
    const s = stat(dir);
    if (!s?.isDirectory() || s.isSymbolicLink()) return null;
    const record = JSON.parse(smallFile(path.join(dir, receipt)));
    return record.owner === owner && validID(record.id) && Number.isSafeInteger(record.revision) &&
      /^[0-9a-f]{64}$/.test(record.sha256) ? record : null;
  } catch { return null; }
}
async function unchanged(dir, record) {
  try { return (await readTree(dir)).sha256 === record.sha256; }
  catch { return false; }
}
// skin-busy-v1 (19 Dec 2026): antivirus scanners briefly lock just-written files, so moving the finished folder fails with
// EPERM/EBUSY/EACCES. Wait and retry for ~10 s, as patch-update.js does (write-retry-v1).
const lockCodes = ["EPERM","EBUSY","EACCES"];
async function moveDir(from, to, signal, before = () => {}) {
  for (let i = 0; ; i++) {
    signal?.throwIfAborted();
    before();
    try { return fs.renameSync(from,to); }
    catch (error) {
      if (i >= 12 || !lockCodes.includes(error.code) || stat(to)) throw error;
      await new Promise(r => setTimeout(r,Math.min(1000,100*(i+1))));
    }
  }
}
// Leftovers in "incoming" are unfinished downloads. They never decide whether a change worked; the next one clears them.
function clearIncoming(work, incoming) {
  try { removeWorkDir(work,incoming); }
  catch (error) { console.warn("Skin download cleanup:",error.message); }
}
function removeWorkDir(work, target) {
  check(path.dirname(target) === work && ["previous","incoming"].includes(path.basename(target)),
    "Invalid staging location");
  const s = stat(target);
  if (!s) return;
  check(s.isDirectory() && !s.isSymbolicLink() && path.dirname(fs.realpathSync(target)) === fs.realpathSync(work),
    "Invalid staging directory");
  fs.rmSync(target, { recursive: true });
}
// The ownership receipt moves with the directory. A crash between renames leaves a recoverable copy.
async function recover(ctx) {
  const { previous, owner, root, report, work } = ctx;
  if (!stat(previous)) return;
  const old = owned(previous, owner);
  check(old, "Unrecognized previous skin. Backup retained.");
  const target = path.join(root, old.id);
  if (!stat(target)) {
    fs.renameSync(previous, target);
    report.restored.push(old.id);
    return;
  }
  const current = owned(target, owner);
  check(current?.id === old.id && current.revision > old.revision && await unchanged(target, current) &&
    await unchanged(previous, old), "Conflicting recovery files. Backup retained.");
  removeWorkDir(work, previous);
}
async function stage(ctx, row, original, staged, signal, stats) {
  const { id, files, bytes } = row;
  const target = path.join(ctx.root,id);
  const controller = new AbortController();
  const transfer = AbortSignal.any([signal, controller.signal]);
  let done = 0, last = 0;
  function advance(amount) {
    done += amount;
    if (done === bytes || done - last >= 524288) {
      last = done;
      ctx.progress(id,done,bytes);
    }
  }
  async function copy(file) {
    transfer.throwIfAborted();
    const out = path.join(staged,file.rel);
    await fs.promises.mkdir(path.dirname(out),{recursive:true});
    if (original?.blobs.get(file.rel)?.oid === file.oid) {
      // Independent copies keep the staged folder isolated from edits to live files.
      await fs.promises.copyFile(path.join(target,file.rel),out,fs.constants.COPYFILE_EXCL);
      stats.reused++;
      advance(file.bytes);
    } else {
      const cached = file.rel === "manifest.json" && ctx.manifests?.get(file.oid);
      const data = cached || await ctx.remote.read(id,file,transfer,advance);
      if (cached) advance(data.length);
      await fs.promises.writeFile(out,data,{flag:"wx"});
      stats.downloaded++;
      stats.bytes += data.length;
    }
  }
  ctx.progress(id,0,bytes);
  await fs.promises.mkdir(staged);
  await copy(files.find(f => f.rel === "manifest.json"));
  const manifest = JSON.parse(fs.readFileSync(path.join(staged,"manifest.json"),"utf8").replace(/^\uFEFF/,""));
  check(manifest.id === id && manifest.version === 1,"Wrong skin manifest");
  if (version(manifest.minAppVersion ?? "0.0.0") > version(ctx.appVersion)) return null;
  const queue = files.filter(f => f.rel !== "manifest.json");
  async function worker() {
    while (queue.length) await copy(queue.shift());
  }
  // Finish or abort every pending write before removing staging on cancellation/failure.
  const workers = Array.from({length:Math.min(4,queue.length)},worker);
  try { await Promise.all(workers); }
  catch (error) {
    controller.abort();
    await Promise.allSettled(workers);
    throw error;
  }
  signal.throwIfAborted();
  const tree = await readTree(staged);
  check(tree.blobs.size === files.length && files.every(f => tree.blobs.get(f.rel)?.oid === f.oid),
    "Staging changed during sync");
  validateManifests(staged,tree);
  return tree.sha256;
}
async function install(ctx, row, signal, stats, request) {
  const { id, tree } = row;
  const { owner, root, work, previous, incoming, reserved, remote } = ctx;
  if (reserved.has(id)) return "reserved";
  const target = path.join(root,id);
  const old = owned(target,owner);
  if (stat(target) && old?.id !== id) return "manual";
  if (!old && !request) return "available";
  if (request && old) return "current";
  if (old?.tree === tree) return "current";
  // GitHub can briefly return a previously seen commit after a push.
  const seen = Array.isArray(old?.prior) ? old.prior : [];
  if (seen.includes(remote.commit)) return "older";
  let original;
  if (old) {
    try { original = await readTree(target); } catch { return "modified"; }
    if (original.sha256 !== old.sha256) return "modified";
  }
  const staged = path.join(incoming,id);
  directory(incoming);
  try {
    const sha256 = await stage(ctx,row,original,staged,signal,stats);
    if (!sha256) return "incompatible";
    const candidate = scan(incoming, reserved);
    check(!candidate.errors.length && !candidate.warnings.length && candidate.list[0]?.id === id,
      "Skin validation failed: " + (candidate.errors[0] || candidate.warnings[0]?.reason || id));
    if (request) check(request.count + candidate.list.length <= MAX_SKINS, "Collection is full. Delete another skin first.");
    const prior = old?.commit ? [old.commit,...seen].slice(0,8) : [];
    const record = {owner,id,tree,bytes:row.bytes,commit:remote.commit,prior,revision:(old?.revision || 0)+1,sha256};
    fs.writeFileSync(path.join(staged,receipt),JSON.stringify(record),{flag:"wx"});
    // A manual install or local edit may have happened while the network requests were pending.
    if (old) {
      if (owned(target,owner)?.sha256 !== old.sha256 || !await unchanged(target,old)) return "modified";
    } else if (stat(target)) return "manual";
    signal.throwIfAborted();
    request?.beforeCommit();
    check(!stat(previous), "Unresolved skin backup");
    if (old) await moveDir(target,previous,signal);
    try {
      await moveDir(staged,target,old ? undefined : signal,old ? undefined : request?.beforeCommit);
    } catch (error) {
      if (old && !stat(target)) fs.renameSync(previous,target);
      throw error;
    }
    if (old) removeWorkDir(work,previous);
    return old ? "updated" : "installed";
  } finally {
    clearIncoming(work,incoming);
  }
}
async function startup({ home, packaged, appVersion, reserved = new Set(), progress = () => {},
    signal = new AbortController().signal, fetchImpl = globalThis.fetch, repository, branch }, ctx = {}) {
  const report = { skins:[], restored:[], errors:[] };
  const work = path.join(home,".skin-updates");
  try {
    const root = directory(path.join(home,"CustomSkins"));
    // main.js holds the single-instance lock. Recovery must work offline too.
    if (stat(work)) directory(work);
    const ownerPath = path.join(work,"owner");
    if (stat(path.join(work,"previous"))) {
      await recover({work,previous:path.join(work,"previous"),root,owner:smallFile(ownerPath).toString(),report});
    }
    // Author checkouts already contain the actual source folders. Never sync over a checkout.
    if (!packaged) return report;
    directory(work);
    if (!stat(ownerPath)) {
      check(!fs.readdirSync(work).length, "Unknown staging files. Leaving them untouched.");
      fs.writeFileSync(ownerPath,crypto.randomBytes(24).toString("hex"),{flag:"wx"});
    }
    const owner = smallFile(ownerPath).toString();
    check(/^[a-f0-9]{48}$/.test(owner), "Invalid updater ownership ID");
    const incoming = path.join(work,"incoming");
    removeWorkDir(work,incoming);
    Object.assign(ctx,{work,root,owner,reserved,report,appVersion,progress,ownerPath,
      previous:path.join(work,"previous"),incoming,
      snapshot: signal => snapshot({repository,branch,signal,fetchImpl,
        reject:error => report.errors.push(error.message)})});
    const deadline = AbortSignal.any([signal,AbortSignal.timeout(120000)]);
    const remote = ctx.remote = await ctx.snapshot(deadline);
    report.source = {repository:remote.repo,branch:remote.branch,commit:remote.commit};
    for (const row of remote.rows) {
      deadline.throwIfAborted();
      const stats = {id:row.id,downloaded:0,reused:0,bytes:0};
      report.skins.push(stats);
      try {
        stats.status = await install(ctx,row,deadline,stats);
      } catch (error) {
        stats.status = signal.aborted ? "skipped" : "failed";
        if (!signal.aborted) report.errors.push(row.id + ": " + error.message);
        if (stat(ctx.previous)) await recover(ctx);
        if (deadline.aborted) break;
      }
    }
  } catch (error) {
    if (!signal.aborted) report.errors.push(error.message);
  } finally {
    if (signal.aborted) report.skipped = true;
    if (report.errors.length) console.warn("Skin updates:",report.errors);
    try {
      fs.writeFileSync(path.join(home,"skin-update-report.json"),JSON.stringify(report,null,2)+"\n");
    } catch (error) {console.warn("Skin update report:",error.message);}
  }
  return report;
}
// Only the main process owns paths, URLs and receipts. Never trust a renderer path or size.
function checkProfile(ctx) {
  check(ctx.owner && stat(ctx.root)?.isDirectory() && stat(ctx.work)?.isDirectory() &&
    smallFile(ctx.ownerPath).toString() === ctx.owner, "Skin folder changed. Restart openVaim.");
}
async function removeInstalled(ctx,id,beforeCommit) {
  const target = path.join(ctx.root,id);
  const record = owned(target,ctx.owner);
  check(record?.id === id && !ctx.reserved.has(id), "Manual skins cannot be deleted here.");
  const protectedMessage = "Local files changed. The skin was kept.";
  check(await unchanged(target,record), protectedMessage);
  checkProfile(ctx);
  beforeCommit();
  check(!stat(ctx.previous) && owned(target,ctx.owner)?.sha256 === record.sha256, protectedMessage);
  // Recheck outside the live folder. A crash here uses the normal startup rollback.
  await moveDir(target,ctx.previous,undefined,beforeCommit);
  try {
    check(await unchanged(ctx.previous,record), protectedMessage);
    checkProfile(ctx);
    beforeCommit();
    removeWorkDir(ctx.work,ctx.previous);
  } catch (error) {
    if (!stat(target) && stat(ctx.previous)) fs.renameSync(ctx.previous,target);
    throw error;
  }
}

function thumbnail(row) {
  return row.files.find(f => f.rel === "ui/thumbnail.png" && f.bytes <= 8*1024*1024);
}
async function describe(ctx,row,signal) {
  const file = row.files.find(f => f.rel === "manifest.json");
  const data = await ctx.remote.read(row.id,file,signal);
  const manifest = JSON.parse(data.toString("utf8").replace(/^\uFEFF/,""));
  validateIdentity(manifest,row.id);
  if (version(manifest.minAppVersion ?? "0.0.0") > version(ctx.appVersion)) return null;
  ctx.manifests.set(file.oid,data);
  const variants = row.files.filter(f => /^variants\/[^/]+\/variant\.json$/.test(f.rel)).length;
  return {id:row.id,weapon:manifest.weapon,name:manifest.name,bytes:row.bytes,
    variants,hasPreview:!!thumbnail(row),tree:row.tree};
}
function createLibrary(options) {
  const ctx = {manifests:new Map()};
  let task, browsing;
  const offers = new Map();
  function local(list) {
    const managed = [];
    for (const skin of list) {
      if (!validID(skin.id) || ctx.reserved.has(skin.id)) continue;
      const record = owned(path.join(ctx.root,skin.id),ctx.owner);
      if (record?.id === skin.id) managed.push({id:skin.id,bytes:record.bytes});
    }
    return managed;
  }
  async function browse(list,retry) {
    if (!ctx.owner) return {available:[],managed:[]};
    checkProfile(ctx);
    const managed = local(list);
    // Catalog traffic starts only when the player opens Collection. No packs or audio.
    const signal = AbortSignal.timeout(14000);
    if (!ctx.remote && !retry && !ctx.report.skipped) return {managed,available:[],offline:true};
    if (!ctx.remote || retry) {
      try {
        const remote = await ctx.snapshot(signal);
        offers.clear();
        ctx.manifests.clear();
        ctx.remote = remote;
      } catch { return {managed,available:[],offline:true}; }
    }
    const queue = ctx.remote.rows.filter(r => !ctx.reserved.has(r.id) && !stat(path.join(ctx.root,r.id)));
    const rows = queue.slice();
    let incomplete = false;
    async function worker() {
      while (queue.length) {
        const row = queue.shift();
        if (offers.has(row.id)) continue;
        try {
          signal.throwIfAborted();
          offers.set(row.id,await describe(ctx,row,signal));
        } catch { incomplete = true; }
      }
    }
    await Promise.all(Array.from({length:Math.min(queue.length,4)},worker));
    return {managed,available:rows.map(r=>offers.get(r.id)).filter(Boolean),incomplete};
  }
  function catalog(list,retry=false) {
    if (task) return Promise.reject(Error("A skin change is in progress."));
    return browsing ||= browse(list,retry).then(result => {
      try { const d = fs.statfsSync(ctx.root); result.free = d.bavail * d.bsize; } catch {} // download-all-v1
      return result;
    }).finally(()=>{ browsing = null; });
  }
  async function preview(id) {
    const descriptor = offers.get(id);
    const row = descriptor && ctx.remote.rows.find(r=>r.id===id);
    const file = row && thumbnail(row);
    if (!file) return null;
    const data = await ctx.remote.read(id,file,AbortSignal.timeout(12000));
    validateThumbnail(data);
    return data;
  }
  async function change(action,id,{count,progress=()=>{},beforeCommit=()=>{}}) {
    check(!task && !browsing,"Wait for the current skin operation to finish.");
    checkProfile(ctx);
    check(validID(id) && !ctx.reserved.has(id),"Invalid skin ID");
    if (stat(ctx.incoming)) clearIncoming(ctx.work,ctx.incoming);
    check(!stat(ctx.previous) && !stat(ctx.incoming),"Restart openVaim to recover a pending skin change.");
    beforeCommit();
    const controller = new AbortController();
    task = {action,id,controller};
    try {
      if (action === "delete") {
        await removeInstalled(ctx,id,beforeCommit);
        return "deleted";
      }
      const row = offers.get(id) && ctx.remote.rows.find(r=>r.id===id);
      check(action === "download" && row && !stat(path.join(ctx.root,id)),"Skin is unavailable or already installed.");
      const signal = AbortSignal.any([controller.signal,AbortSignal.timeout(180000)]);
      const stats = {downloaded:0,reused:0,bytes:0};
      const status = await install({...ctx,progress},row,signal,stats,{count,beforeCommit(){
        checkProfile(ctx);
        beforeCommit();
      }});
      check(status === "installed","Skin folder changed or requires a newer app.");
      return status;
    } finally { task = null; }
  }
  return {
    home:options.home,nativeDir:options.nativeDir,
    start:()=>startup(options,ctx),catalog,preview,change,
    managed(id) {
      if (!ctx.owner || !validID(id) || ctx.reserved.has(id)) return false;
      checkProfile(ctx);
      return owned(path.join(ctx.root,id),ctx.owner)?.id === id;
    },
    cancel(id) {
      if (task?.action === "download" && task.id === id) task.controller.abort();
    }
  };
}
module.exports = { startup, createLibrary };
