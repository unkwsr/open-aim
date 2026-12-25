// Agents whose files may not be installed. Every list asks here first and leaves out an agent whose files are missing.
const fs = require("node:fs");
const path = require("node:path");

const LOCAL_AGENTS = [{ id: "hush", name: "Hush" }];

const isFile = (file) => { try { return fs.statSync(file).isFile(); } catch { return false; } };

function localAgents(nativeDir) {
  const assets = path.join(nativeDir, "assets-local");
  const found = [];
  for (const { id, name } of LOCAL_AGENTS) {
    const arms = path.join(assets, "aim-viewmodel", id + "-player-arms");
    const agent = {
      id, name,
      // A bot can wear the body; the player can pick the agent when her arms are here too.
      body: isFile(path.join(assets, "content", "agents", id + ".pack")),
      arms: [".json", ".bin", ".png"].every((ext) => isFile(arms + ext)),
      icon: isFile(path.join(assets, "local", "loading", "faces", id + ".png")),
      model: null,
    };
    if (!agent.body && !agent.arms) continue;
    const extracted = path.join(assets, "agents-extracted", id);
    try {
      const mesh = JSON.parse(fs.readFileSync(path.join(extracted, "mesh.json"), "utf-8"));
      if (isFile(path.join(extracted, "mesh.bin")) && isFile(path.join(extracted, id + "-albedo.png"))) {
        agent.model = { verts: mesh.verts, tris: mesh.tris, layout: mesh.layout, mean: mesh.mean,
          bin: `local/${id}/mesh.bin`, albedo: `local/${id}/${id}-albedo.png`, orm: `local/${id}/${id}-orm.png` };
      }
    } catch {}
    found.push(agent);
  }
  return found;
}

// The file behind a web address, or null. Only the exact addresses of a known agent are answered.
function localAgentFile(nativeDir, urlPath) {
  const assets = path.join(nativeDir, "assets-local");
  for (const { id } of LOCAL_AGENTS) {
    let file = null;
    if (urlPath === `/local/loading/faces/${id}.png`) file = path.join(assets, "local", "loading", "faces", id + ".png");
    for (const name of ["mesh.bin", id + "-albedo.png", id + "-orm.png"]) {
      if (urlPath === `/aim-agents/local/${id}/${name}`) file = path.join(assets, "agents-extracted", id, name);
    }
    if (file) return isFile(file) ? file : null;
  }
  return null;
}

module.exports = { LOCAL_AGENTS, localAgents, localAgentFile };
