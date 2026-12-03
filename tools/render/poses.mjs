import { readdirSync, readFileSync, writeFileSync } from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = fileURLToPath(new URL("../../", import.meta.url));
const upstream = process.env.AIMVAL_UPSTREAM || path.join(root, ".upstream", "open-aim");
const source = path.join(upstream, "scenarios");
const read = name => JSON.parse(readFileSync(name, "utf8"));
const drillFiles = readdirSync(source).filter(file => file.endsWith(".json")).sort();
const drills = drillFiles.map(file => {
    const { doc } = read(path.join(source, file)).scene ?? {};
    return [file, typeof doc === "string" ? JSON.parse(doc) : doc];
});
const { maps } = read(path.join(root, "data/maps.json"));
const catalog = { upstream: "unkwsr/open-aim@f74986c", maps: {} };

// openVaim app/site/next/js/BiMsX6Xn.js:44 (f74986c), C5 and vt.eye.stand.
const stand = 1.75;
for (const [map, info] of Object.entries(maps)) {
    const spawns = new Map();
    const mapDrills = drills.filter(([, doc]) => doc?.environment?.map === map && doc.playerSpawn);
    mapDrills.sort((a, b) => Number(info.spawnSource.endsWith(b[0])) -
                             Number(info.spawnSource.endsWith(a[0])));
    for (const [source, { playerSpawn: spawn, environment }] of mapDrills) {
        const { x, y, z } = spawn.position;
        const key = [x, y, z].map(value => Math.round(value * 10)).join(",");
        if (!spawns.has(key)) {
            spawns.set(key, { source, eye: [x, y + stand, z], yaw: spawn.yaw ?? 0,
                              pitch: spawn.pitch ?? 0, environment });
        }
    }
    const bases = [...spawns.values()];
    if (!bases.length) throw new Error(`No drill spawns for ${map}`);
    const poses = bases.slice(0, 10);
    for (let i = poses.length; i < 10; ++i) {
        const derived = i - bases.length;
        const pose = bases[derived % bases.length];
        const sweep = 1 + Math.floor(derived / bases.length);
        const yaw = pose.yaw + (sweep % 2 ? 1 : -1) * Math.ceil(sweep / 2) * Math.PI / 6;
        poses.push({ ...pose, yaw });
    }
    catalog.maps[map] = poses;
}
writeFileSync(path.join(root, "data/render/poses.json"), JSON.stringify(catalog, null, 2) + "\n");
