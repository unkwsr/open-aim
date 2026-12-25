// Agents extracted from the player's own install are offered only while their files are there.
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const { localAgents, localAgentFile } = require("../app/local-agents.js");

function fixture(t) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), "openvaim-agent-"));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  const put = (rel, data = "x") => {
    const file = path.join(root, "assets-local", rel);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, data);
    return file;
  };
  return { root, put };
}

test("without her files Hush is not offered and no address answers", (t) => {
  const { root } = fixture(t);
  assert.deepEqual(localAgents(root), []);
  assert.equal(localAgentFile(root, "/local/loading/faces/hush.png"), null);
});

test("body, arms, icon and 3D model are reported separately", (t) => {
  const { root, put } = fixture(t);
  put("content/agents/hush.pack");
  assert.deepEqual(localAgents(root), [{ id: "hush", name: "Hush", body: true, arms: false, icon: false, model: null }]);
  for (const ext of ["json", "bin", "png"]) put("aim-viewmodel/hush-player-arms." + ext);
  const face = put("local/loading/faces/hush.png");
  put("agents-extracted/hush/mesh.json", JSON.stringify({ verts: 3, tris: 1, layout: [0, 1], mean: [1, 2, 3] }));
  const mesh = put("agents-extracted/hush/mesh.bin");
  put("agents-extracted/hush/hush-albedo.png");
  const [hush] = localAgents(root);
  assert.equal(hush.arms, true);
  assert.equal(hush.icon, true);
  assert.equal(hush.model.bin, "local/hush/mesh.bin");
  assert.equal(localAgentFile(root, "/local/loading/faces/hush.png"), face);
  assert.equal(localAgentFile(root, "/aim-agents/local/hush/mesh.bin"), mesh);
});

test("a damaged mesh.json only loses the 3D model", (t) => {
  const { root, put } = fixture(t);
  put("content/agents/hush.pack");
  put("agents-extracted/hush/mesh.json", "{");
  assert.equal(localAgents(root)[0].model, null);
});

test("other addresses never reach the asset folder", (t) => {
  const { root, put } = fixture(t);
  put("content/agents/hush.pack");
  put("agents-extracted/hush/import.json");
  for (const url of ["/aim-agents/local/hush/import.json", "/aim-agents/local/hush/../../content/agents/hush.pack",
    "/aim-agents/local/other/mesh.bin", "/local/loading/faces/jett.png"]) assert.equal(localAgentFile(root, url), null);
});
