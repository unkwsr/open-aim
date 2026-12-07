import { randomInt } from 'node:crypto';
import { readFileSync } from 'node:fs';

function read(relative) {
    return JSON.parse(readFileSync(new URL(relative, import.meta.url), 'utf8'));
}

const maps = new Map();
const mapNames = new Map();
for (const [id, map] of Object.entries(read('../../data/maps.json').maps)) {
    const entry = { id, name: map.name, image: `/aim-maps/${id}.cover.webp` };
    maps.set(id, entry);
    mapNames.set(map.name.toLowerCase(), id);
}
const randomMap = { id: 'random', name: 'Random', image: null };

export function mapInfo(value) {
    if (typeof value !== 'string') return null;
    const key = value.trim().toLowerCase();
    if (!key) return null;
    if (key === 'random') return randomMap;
    const id = maps.has(key) ? key : mapNames.get(key);
    return id ? maps.get(id) : null;
}

export function randomMapId() {
    return [...maps.keys()][randomInt(maps.size)];
}

const loadouts = read('../../data/rulesets/duels.json').loadouts;
const weaponTiers = new Map(loadouts.map(({ name, weapons }) => [name.toLowerCase(), weapons]));
const weapons = new Set(loadouts.flatMap(({ weapons }) => weapons));

export function weaponInfo(value) {
    if (typeof value !== 'string') return null;
    const key = value.trim().toLowerCase();
    if (key === 'any') return { id: 'any', random: false };
    const tier = /^random-(.*)$/.exec(key);
    if (tier && weaponTiers.has(tier[1])) {
        return { id: key, random: true, tier: tier[1] };
    }
    if (weapons.has(key)) return { id: key, random: false };
    return null;
}

export function randomWeaponId(tier) {
    const list = weaponTiers.get(tier);
    return list?.length ? list[randomInt(list.length)] : null;
}
