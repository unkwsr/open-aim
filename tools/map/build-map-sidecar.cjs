const { readFileSync, writeFileSync } = require("node:fs");

const [output, ...parts] = process.argv.slice(2);
if (!output?.endsWith(".visual.json") || parts.length === 0) {
    console.error("Usage: node build-map-sidecar.cjs <map>.visual.json <part.json> ...");
    process.exit(1);
}

const merged = { materials: [], vfx: [] };
const names = new Set();
for (const part of parts) {
    const data = JSON.parse(readFileSync(part, "utf8"));
    if (!data || typeof data !== "object" || Array.isArray(data)) {
        throw new Error(`${part} requires a sidecar object`);
    }
    for (const key of Object.keys(merged)) {
        if (!Object.hasOwn(data, key)) {
            continue;
        }
        if (!Array.isArray(data[key])) {
            throw new Error(`${part} requires an array for ${key}`);
        }
        for (const entry of data[key]) {
            if (!entry || typeof entry !== "object" || Array.isArray(entry)) {
                throw new Error(`${part} requires objects in ${key}`);
            }
            if (key === "materials") {
                if (typeof entry.name !== "string" || !entry.name || names.has(entry.name)) {
                    throw new Error(`${part} has a missing or duplicate material name`);
                }
                names.add(entry.name);
            }
            merged[key].push(entry);
        }
    }
}

writeFileSync(output, JSON.stringify(merged, null, 2) + "\n", { encoding: "utf8", flag: "wx" });
