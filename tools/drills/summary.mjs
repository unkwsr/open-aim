// Counts drills per type, map and behavior kind from the C++ scene doc loader
// and checks them against docs/parity/INVENTORY.md.
//
//   node tools/drills/summary.mjs [--exe <aimval_drills>] [--upstream <open-aim>]
//
// The loader output comes from `aimval_drills --summary <scenarios>`.

import { spawnSync } from 'node:child_process';
import { existsSync, readFileSync, readdirSync, statSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const root = resolve(here, '..', '..');

function parseArgs(argv) {
    const options = {
        exe: null,
        upstream: process.env.AIMVAL_UPSTREAM ?? join(root, '.upstream', 'open-aim'),
        inventory: join(root, 'docs', 'parity', 'INVENTORY.md'),
    };
    for (let i = 0; i < argv.length; i += 1) {
        const arg = argv[i];
        if (arg === '--exe') {
            i += 1;
            options.exe = resolve(argv[i]);
        } else if (arg === '--upstream') {
            i += 1;
            options.upstream = resolve(argv[i]);
        } else if (arg === '--inventory') {
            i += 1;
            options.inventory = resolve(argv[i]);
        } else {
            console.error(`unknown argument: ${arg}`);
            process.exit(2);
        }
    }
    return options;
}

function findExecutable(explicit) {
    if (explicit) {
        return existsSync(explicit) ? explicit : null;
    }
    const buildDir = join(root, 'build');
    if (!existsSync(buildDir)) {
        return null;
    }
    const names = process.platform === 'win32' ? ['aimval_drills.exe'] : ['aimval_drills'];
    let best = null;
    for (const preset of readdirSync(buildDir)) {
        for (const name of names) {
            const candidate = join(buildDir, preset, 'apps', 'tests', name);
            if (!existsSync(candidate)) {
                continue;
            }
            const time = statSync(candidate).mtimeMs;
            if (!best || time > best.time) {
                best = { path: candidate, time };
            }
        }
    }
    return best ? best.path : null;
}

function parseTable(markdown, heading) {
    const lines = markdown.split(/\r?\n/);
    const start = lines.findIndex((line) => line.trim() === heading);
    if (start < 0) {
        return [];
    }
    const rows = [];
    for (let i = start + 1; i < lines.length; i += 1) {
        const line = lines[i].trim();
        if (line === '') {
            if (rows.length > 0) {
                break;
            }
            continue;
        }
        if (!line.startsWith('|')) {
            break;
        }
        const cells = line
            .slice(1, -1)
            .split('|')
            .map((cell) => cell.trim());
        if (cells.every((cell) => /^-+$/.test(cell))) {
            continue;
        }
        if (cells[0] === 'Type' || cells[0] === 'Behavior' || cells[0] === 'Id') {
            continue;
        }
        rows.push(cells);
    }
    return rows;
}

function count(records, keyOf) {
    const counts = new Map();
    for (const record of records) {
        const key = keyOf(record) ?? '(none)';
        counts.set(key, (counts.get(key) ?? 0) + 1);
    }
    return counts;
}

function printSection(title, actual, expected, noteForExtra = '') {
    console.log(`\n${title}`);
    console.log(`${'name'.padEnd(16)} ${'loader'.padStart(7)} ${'inventory'.padStart(10)}`);
    const keys = [...new Set([...actual.keys(), ...expected.keys()])].sort();
    for (const key of keys) {
        const have = actual.get(key) ?? 0;
        const want = expected.get(key);
        const mark =
            want === undefined ? noteForExtra : want === have ? '' : ' MISMATCH';
        console.log(
            `${key.padEnd(16)} ${String(have).padStart(7)} ` +
                `${String(want ?? '-').padStart(10)}${mark}`,
        );
    }
}

function compare(actual, expected) {
    const problems = [];
    for (const [key, want] of expected) {
        const have = actual.get(key) ?? 0;
        if (have !== want) {
            problems.push(`${key}: loader ${have}, inventory ${want}`);
        }
    }
    for (const [key, have] of actual) {
        if (!expected.has(key) && have > 0) {
            problems.push(`${key}: loader ${have}, inventory has no row`);
        }
    }
    return problems;
}

// Map packs under app/site/aim-maps get a row in the inventory. Drills on a map
// whose files live elsewhere (Abyss comes from base/aim-maps) have no row, so
// their counts are checked against the drill total instead.
function compareMaps(actual, expected, total) {
    const problems = [];
    let extra = 0;
    for (const [key, want] of expected) {
        const have = actual.get(key) ?? 0;
        if (have !== want) {
            problems.push(`${key}: loader ${have}, inventory ${want}`);
        }
    }
    for (const [key, have] of actual) {
        if (!expected.has(key)) {
            extra += have;
        }
    }
    const inventoryTotal = [...expected.values()].reduce((sum, value) => sum + value, 0);
    if (inventoryTotal + extra !== total) {
        problems.push(
            `map rows cover ${inventoryTotal + extra} drills, loader loaded ${total}`,
        );
    }
    return problems;
}

const options = parseArgs(process.argv.slice(2));
const scenarios = join(options.upstream, 'scenarios');
if (!existsSync(scenarios)) {
    console.error(`upstream drills not found at ${scenarios}`);
    process.exit(2);
}
const exe = findExecutable(options.exe);
if (!exe) {
    console.error('aimval_drills not built. Run cmake --build --preset dev (or pass --exe).');
    process.exit(2);
}
if (!existsSync(options.inventory)) {
    console.error(`inventory not found at ${options.inventory}`);
    process.exit(2);
}

const run = spawnSync(exe, ['--summary', scenarios], {
    encoding: 'utf8',
    maxBuffer: 256 * 1024 * 1024,
});
if (run.error) {
    console.error(`failed to run ${exe}: ${run.error.message}`);
    process.exit(1);
}
if (run.status !== 0) {
    console.error(run.stderr.trim() || `${exe} exited ${run.status}`);
    process.exit(1);
}
const drills = JSON.parse(run.stdout);

const inventory = readFileSync(options.inventory, 'utf8');

const actualTypes = count(drills, (drill) => drill.type);
const expectedTypes = new Map(
    parseTable(inventory, '## Drills by type').map((cells) => [cells[0], Number(cells[1])]),
);
const actualMaps = count(drills, (drill) => drill.mapId);
const expectedMaps = new Map(
    parseTable(inventory, '## Maps').map((cells) => [cells[0], Number(cells[2])]),
);
const actualBehaviors = count(drills.flatMap((drill) => drill.behaviorKinds), (kind) => kind);
const expectedBehaviors = new Map(
    parseTable(inventory, '## Bot behaviors used by drills').map((cells) => [
        cells[0],
        Number(cells[1]),
    ]),
);

const warnings = drills.reduce((sum, drill) => sum + (drill.warnings ?? 0), 0);
console.log(`${drills.length} drills loaded from ${scenarios} (${warnings} loader warnings)`);

printSection('drills by type', actualTypes, expectedTypes);
printSection('drills by map', actualMaps, expectedMaps, ' (no inventory row)');
printSection('drills per behavior kind', actualBehaviors, expectedBehaviors);

const problems = [
    ...compare(actualTypes, expectedTypes),
    ...compareMaps(actualMaps, expectedMaps, drills.length),
    ...compare(actualBehaviors, expectedBehaviors),
];
if (problems.length > 0) {
    console.error(`\ncounts differ from ${options.inventory}:`);
    for (const problem of problems) {
        console.error(`  ${problem}`);
    }
    process.exit(1);
}
console.log(`\ncounts match ${options.inventory}`);
