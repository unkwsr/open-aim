// Catalog metadata from open-aim scenarios/*.json @f74986c.
import { readdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const source = join(process.argv[2], 'scenarios');
const drills = readdirSync(source).filter(name => name.endsWith('.json')).map(file => {
    const { item, scene } = JSON.parse(readFileSync(join(source, file), 'utf8'));
    const doc = typeof scene.doc === 'string' ? JSON.parse(scene.doc) : scene.doc;
    return {
        id: item.shareCode,
        file,
        name: item.name.replace(/[\u2013\u2014]/g, '-'),
        map: doc.environment?.map ?? item.mapId ?? '',
        type: item.type,
        weapon: doc.rules.weapon,
    };
});
if (drills.length !== new Set(drills.map(drill => drill.id)).size) {
    throw new Error('Duplicate drill ID');
}
writeFileSync(new URL('../../data/ui/drills.json', import.meta.url),
    JSON.stringify(drills, null, 2) + '\n');
