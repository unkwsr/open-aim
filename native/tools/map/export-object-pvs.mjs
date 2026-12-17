// object-pvs-native-v1: copies the web's per-object PVS (aim-maps/<id>.pvsobj.json.gz) next to the
// native map packs as plain JSON (<maps>/<id>.pvsobj.json); native has no gzip reader.
// Usage: node tools/map/export-object-pvs.mjs <web aim-maps folder> <native content/maps folder>
import fs from "node:fs";
import path from "node:path";
import zlib from "node:zlib";

const [from, to] = process.argv.slice(2);
if (!from || !to) {
  console.error("usage: export-object-pvs.mjs <web aim-maps> <native content/maps>");
  process.exit(2);
}
for (const file of fs.readdirSync(from).filter((f) => f.endsWith(".pvsobj.json.gz"))) {
  const id = file.slice(0, -".pvsobj.json.gz".length);
  if (!fs.existsSync(path.join(to, id + ".pack"))) continue;
  const data = JSON.parse(zlib.gunzipSync(fs.readFileSync(path.join(from, file))));
  const out = {
    map: data.map, cell: data.cell, layer: data.layer, eyeOffset: data.eyeOffset ?? 0,
    objects: data.objects, cells: data.cells,
  };
  const target = path.join(to, id + ".pvsobj.json");
  fs.writeFileSync(target, JSON.stringify(out));
  console.log(id, data.objects.length, "objects", Object.keys(data.cells).length, "cells",
              Math.round(fs.statSync(target).size / 1024), "KB");
}
