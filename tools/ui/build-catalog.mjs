// Catalog metadata from open-aim scenarios/*.json @91eb5be.
import { readdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const clean = (text) => String(text || '').replace(/[\u2013\u2014]/g, '-');
const source = join(process.argv[2], 'scenarios');
const drills = readdirSync(source).filter(name => name.endsWith('.json')).map(file => {
    const { item, scene } = JSON.parse(readFileSync(join(source, file), 'utf8'));
    const doc = typeof scene.doc === 'string' ? JSON.parse(scene.doc) : scene.doc;
    return {
        id: item.shareCode,
        file,
        name: clean(item.name),
        map: doc.environment?.map ?? item.mapId ?? '',
        type: item.type,
        weapon: doc.rules.weapon,
        playCount: Number(item.playCount) || 0,
        sort: Number(item.sort) || 0,
        description: clean(item.description || scene.description || ''),
        buyMenu: doc.rules?.buyMenu !== false && doc.rules?.weapon !== 'melee',
        duration: Number(doc.rules?.duration) || 0,
        trackNoFire: doc.rules?.trackNoFire === true,
    };
});
if (drills.length !== new Set(drills.map(drill => drill.id)).size) {
    throw new Error('Duplicate drill ID');
}
drills.sort((a, b) => a.sort - b.sort || a.file.localeCompare(b.file));
writeFileSync(new URL('../../data/ui/drills.json', import.meta.url),
    JSON.stringify(drills, null, 2) + '\n');
