// Checks the committed map visual sidecars and their image references.
// Usage: node --test tools/map/map-sidecars.test.cjs
const assert = require("node:assert/strict");
const { existsSync, readFileSync, readdirSync } = require("node:fs");
const { dirname, join } = require("node:path");
const test = require("node:test");

const root = join(__dirname, "..", "..");
const mapDir = join(root, "data", "overrides", "aim-maps");
const catalog = JSON.parse(readFileSync(join(root, "data", "maps.json"), "utf8"));
const sidecars = readdirSync(mapDir).filter((name) => name.endsWith(".visual.json"));
const imagePattern = /\.(png|webp|avif|jpg|jpeg|ktx2)$/;
const number = (value) => typeof value === "number" && Number.isFinite(value);

function checkImage(name, where) {
    assert.equal(typeof name, "string", `${where} requires an image name`);
    assert.match(name, /^[A-Za-z0-9_.-]+$/, `${where} has an unsafe image name ${name}`);
    assert.ok(imagePattern.test(name), `${where} requires a supported image, got ${name}`);
    assert.ok(existsSync(join(mapDir, name)), `${where} references a missing image ${name}`);
}

test("committed sidecars exist", () => {
    assert.ok(sidecars.length >= 2, "expected the Bind and Plummet sidecars");
});

for (const name of sidecars) {
    test(`${name} parses and references existing images`, () => {
        const mapId = name.slice(0, -".visual.json".length);
        assert.ok(catalog.maps[mapId], `${name} has no map entry in data/maps.json`);
        const document = JSON.parse(readFileSync(join(mapDir, name), "utf8"));
        assert.ok(document && typeof document === "object" && !Array.isArray(document));
        const materials = document.materials ?? [];
        const effects = document.vfx ?? [];
        const floors = document.floors ?? [];
        assert.ok(Array.isArray(materials) && Array.isArray(effects) && Array.isArray(floors));
        for (const floor of floors) {
            assert.ok(typeof floor.material === "string" && floor.material.length > 0);
            assert.ok(number(floor.height));
            if ("lightmapInstance" in floor) {
                assert.ok(Number.isSafeInteger(floor.lightmapInstance) && floor.lightmapInstance >= 0);
            }
            for (const limit of [floor.min, floor.max]) {
                assert.ok(Array.isArray(limit) && limit.length === 2 && limit.every(number));
            }
            assert.ok(floor.min.every((value, axis) => value < floor.max[axis]));
        }
        const materialNames = new Set();
        for (const [index, material] of materials.entries()) {
            const where = `${name} materials[${index}]`;
            assert.ok(material && typeof material === "object" && !Array.isArray(material));
            assert.ok(typeof material.name === "string" && material.name.length > 0,
                `${where} requires a material name`);
            assert.ok(!materialNames.has(material.name), `${where} duplicates ${material.name}`);
            materialNames.add(material.name);
            for (const channel of ["normal", "mra", "emissive"]) {
                if (channel in material) checkImage(material[channel], `${where} ${channel}`);
            }
            if ("panner" in material) {
                assert.ok(Array.isArray(material.panner), `${where} panner must be an array`);
                const channels = new Set();
                for (const [panIndex, pan] of material.panner.entries()) {
                    const panWhere = `${where} panner[${panIndex}]`;
                    assert.ok(["baseColor", "normal", "mra", "emissive"].includes(pan.map),
                        `${panWhere} has unknown channel ${pan.map}`);
                    assert.ok(!channels.has(pan.map), `${panWhere} duplicates ${pan.map}`);
                    channels.add(pan.map);
                    assert.ok(number(pan.u) && Math.abs(pan.u) <= 100, `${panWhere} requires u`);
                    assert.ok(number(pan.v) && Math.abs(pan.v) <= 100, `${panWhere} requires v`);
                }
            }
            for (const key of ["emissiveGain", "roughness", "metallic"]) {
                if (key in material) {
                    assert.ok(number(material[key]) && material[key] >= 0,
                        `${where} requires a nonnegative ${key}`);
                }
            }
        }
        const systems = new Set();
        for (const [index, effect] of effects.entries()) {
            const where = `${name} vfx[${index}]`;
            assert.ok(effect && typeof effect === "object" && !Array.isArray(effect));
            assert.ok(effect.kind === "card" || effect.kind === "particle",
                `${where} has unknown kind ${effect.kind}`);
            if (effect.system !== undefined) {
                assert.ok(typeof effect.system === "string" && effect.system.length > 0,
                    `${where} requires a nonempty system name`);
                assert.ok(!systems.has(effect.system), `${where} duplicates ${effect.system}`);
                systems.add(effect.system);
            }
            for (const key of ["position", "size", "velocity", "color"]) {
                if (key in effect) {
                    const width = key === "color" ? 4 : 3;
                    assert.ok(Array.isArray(effect[key]) && effect[key].length === width &&
                        effect[key].every(number), `${where} requires ${width} finite ${key} values`);
                }
            }
            assert.ok(Array.isArray(effect.layers) && effect.layers.length >= 1 &&
                effect.layers.length <= 2, `${where} requires one or two layers`);
            for (const [layerIndex, layer] of effect.layers.entries()) {
                const layerWhere = `${where} layers[${layerIndex}]`;
                checkImage(layer.texture, layerWhere);
                for (const key of ["scale", "speed"]) {
                    if (key in layer) {
                        assert.ok(Array.isArray(layer[key]) && layer[key].length === 2 &&
                            layer[key].every(number), `${layerWhere} requires two ${key} values`);
                    }
                }
            }
            for (const key of ["depthFade", "displacement", "frequency", "rate", "lifetime"]) {
                if (key in effect) {
                    assert.ok(number(effect[key]), `${where} requires a finite ${key}`);
                }
            }
        }
    });
}
