import { execFileSync } from 'node:child_process';
import { createPrivateKey } from 'node:crypto';
import {
    copyFileSync, existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, realpathSync,
    rmSync, statSync, writeFileSync,
} from 'node:fs';
import { dirname, isAbsolute, join, relative, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { ffmpegPath } from '../skins/lib/skin-extras.cjs';
import { classify } from '../upstream/rules.mjs';
import { loadLock, upstreamDir } from '../upstream/lib.mjs';
import { checkReleaseFiles, deploy, hash, metadata, readOptional } from './deploy.mjs';
import { generate, publicHex } from './keygen.mjs';
import { open, seal } from './signatures.mjs';

const args = process.argv.slice(2);
const [channel, promote, localRoot, revisionArg] = args.filter(arg => !arg.startsWith('--'));
const localRevision = revisionArg === '-' ? undefined : revisionArg;
const skipContent = Boolean(localRoot && args.includes('--skip-content'));
const keepLauncher = args.includes('--keep-launcher');
const keepSetup = keepLauncher || args.includes('--keep-setup');
const repo = realpathSync(fileURLToPath(new URL('../..', import.meta.url)));
const release = join(repo, 'build', 'release');
const scratch = join(repo, 'build', 'tmp');
const realKey = readFileSync(join(repo, 'apps/installer_common/public_key.hpp'), 'utf8')
    .match(/production_public_key = "([a-f0-9]{64})"/)?.[1];

function git(directory, args) {
    return execFileSync('git', ['-C', directory, ...args], {
        encoding: 'utf8', maxBuffer: 8 * 1024 * 1024,
    }).trimEnd();
}

function content(inventory) {
    if (inventory.commit !== loadLock().commit) throw new Error('Upstream inventory is stale');
    if (skipContent) return { upstreamCommit: '0'.repeat(40), files: [] };
    const groups = new Map();
    const files = [];
    // The importer reads these pinned runtime assets in addition to inventory import buckets.
    const agentDependencies = new Set([
        'app/site/next/js/CnrSARj_.js',
        'app/site/next/js/CnrSARj_.models.bin',
        'base/img/bot-orm.pP6PTVb1.jpg',
        'base/img/bot-s0.BPbMfJpR.jpg',
        'base/img/bot-s2.HE7WIqUC.jpg',
        'base/img/bot-s3.dOprzjDO.jpg',
        'base/img/phoenix-orm.wei3MwBl.jpg',
        'base/img/phoenix.CEGH5otU.jpg',
        'base/img/vandal.DijYaig_.jpg',
    ]);
    for (const record of git(upstreamDir({}), ['ls-tree', '-rlz', inventory.commit]).split('\0')) {
        if (!record) continue;
        const tab = record.indexOf('\t');
        const path = record.slice(tab + 1);
        const rule = classify(path);
        const agentDependency = agentDependencies.delete(path);
        if (rule.action !== 'import' && !agentDependency && !path.startsWith('base/media/') &&
            !path.startsWith('app/site/local/loading/') && !path.startsWith('app/site/local/skies/') &&
            // jett-smoke holds the Cloudburst puff and wind textures that aimval_import --all copies.
            !path.startsWith('app/site/local/jett-smoke/')) {
            continue;
        }
        const [mode, type, gitBlob, rawSize] = record.slice(0, tab).trim().split(/\s+/);
        if (mode !== '100644' && mode !== '100755' || type !== 'blob') {
            throw new Error(`Unsupported upstream file: ${path}`);
        }
        const size = Number(rawSize);
        if (rule.action === 'import') {
            const count = groups.get(rule.bucket) ?? { files: 0, bytes: 0 };
            count.files++;
            count.bytes += size;
            groups.set(rule.bucket, count);
        }
        files.push({ path, size, gitBlob });
    }
    if (agentDependencies.size) {
        throw new Error(`Missing pinned agent dependencies: ${[...agentDependencies].join(', ')}`);
    }
    for (const [bucket, expected] of Object.entries(inventory.buckets)) {
        if (!bucket.startsWith('import:')) continue;
        const actual = groups.get(bucket.slice(7));
        if (actual?.files !== expected.files || actual.bytes !== expected.bytes) {
            throw new Error(`Upstream inventory disagrees with ${bucket}`);
        }
    }
    return { upstreamCommit: inventory.commit, files };
}

function artifact(name) {
    const matches = ['apps/client', 'apps/import', 'apps/tools', 'apps/setup',
        'apps/launcher', 'apps/installer', ''].map(dir => join(release, dir, name))
        .filter(existsSync);
    if (matches.length !== 1) {
        throw new Error(`Expected exactly one release artifact named ${name}`);
    }
    return matches[0];
}

function devAssets(add, stage) {
    // The private channel carries only the generated runtime files this release uses.
    const root = process.env.AIMVAL_RELEASE_ASSETS || join(repo, 'assets-local');
    // skins.json is the mark of skins, banners and sounds imported from a VALORANT install. Those stay
    // on that PC, so such a folder is never the source of a release.
    if (existsSync(join(root, 'skins.json'))) {
        throw new Error(`${root} holds imported VALORANT assets (skins.json). Release from a clean checkout.`);
    }
    const registry = JSON.parse(readFileSync(join(repo, 'data/skins/registry.json'), 'utf8'));
    const prelude = registry.skins.find(skin => skin.family === 'prelude-chaos-vandal');
    const required = ['ui/hud/ammo_icon.png', 'ui/hud/minimap_player.png',
        'ui/hud/frames/bottom_outline.png', 'ui/hud/frames/score_backing.png'];
    for (const variant of prelude.variants) {
        for (const ext of ['bin', 'json', 'equip.bin', 'equip.json', 'vfx.bin', 'vfx.json']) {
            required.push(`aim-viewmodel/${variant.id}.${ext}`);
        }
        for (const ext of ['bin', 'json']) required.push(`aim-skin3p/${variant.id}.${ext}`);
        required.push(`aim-ui/collection/vandal--${variant.id}.png`);
    }
    const kuronami = registry.skins.find(skin => skin.family === 'kuronami-vandal');
    for (const variant of kuronami.variants) {
        for (const ext of ['json', 'vfx.bin', 'vfx.json']) {
            required.push(`aim-viewmodel/${variant.id}.${ext}`);
        }
    }
    required.push('aim-viewmodel/kuronami-vandal-standard.bin', 'aim-viewmodel/kuronami-vandal-purple.bin');
    const jade = registry.skins.find(skin => skin.family === 'champions-2024-jade-sword');
    for (const ext of ['bin', 'json', 'equip.bin', 'equip.json', 'motions.bin', 'motions.json', 'vfx.bin', 'vfx.json']) {
        required.push(`aim-viewmodel/${jade.family}.${ext}`);
    }
    required.push('aim-ui/collection/melee--champions-2024-jade-sword.png');
    const readData = path => JSON.parse(readFileSync(join(repo, 'data', path), 'utf8'));
    const kayoArms = readData('render/viewmodel-graphs.json').kayo_arms + '.pack';
    const kayoPack = `viewmodels/${kayoArms}`;
    required.push('content/' + kayoPack, 'content/agents/kayo.pack', 'agent-effects/kayo-face.json');
    const skies = Object.values(readData('map-skyboxes.json').maps).map(map => map.texture);
    const ambience = new Set(Object.values(readData('map-ambience.json').maps)
        .flatMap(map => map.clips.map(clip => clip.path)));
    for (const path of [...required, ...skies, ...ambience]) {
        if (!existsSync(join(root, path))) throw new Error(`Missing Dev runtime asset: ${path}`);
    }

    const shipped = new Set(ambience);
    const ship = (path, source) => {
        shipped.add(relative(root, source).split(sep).join('/'));
        return add(path, source);
    };
    const files = Object.entries({
        'agent-effects': /./,
        'aim-viewmodel': /^(prelude-chaos-vandal|kuronami-vandal|champions-2024-jade-sword)([.-].*)?\.(bin|json|png)$/,
        'aim-skin3p': /^prelude-chaos-vandal-.*\.(bin|json|png)$/,
        'aim-ui/collection': /^(vandal--prelude-chaos-vandal-.*|melee--champions-2024-jade-sword)\.png$/,
        'media/prelude-chaos-vandal': /\.(wav|ogg|mp3|json)$/,
        'media/kuronami-vandal': /\.(wav|ogg|mp3|json)$/,
        'ui/ads/demonstone': /\.png$/,
        'ui/ads/kuronami-vandal': /\.png$/,
        'ui/hud': /\.png$/,
        'ui/killbanner': /\.png$/,
    }).flatMap(([directory, allowed]) =>
        readdirSync(join(root, directory), { recursive: true, withFileTypes: true })
            .filter(entry => entry.isFile() && allowed.test(entry.name))
            .map(entry => join(entry.parentPath, entry.name))
            .sort()
            .map(source => ship('data/overrides/' + relative(root, source).split(sep).join('/'), source)));
    for (const path of skies) files.push(ship('data/overrides/' + path, join(root, path)));
    files.push(ship('content-src/packs/' + kayoPack, join(root, 'content', kayoPack)));
    // The agent renderer resolves the local KAY/O bot through the data/overrides layer.
    files.push(ship('data/overrides/content/agents/kayo.pack', join(root, 'content/agents/kayo.pack')));
    // Every other local asset must be listed here, so a new one cannot silently miss the release.
    const localOnly = [
        /^_work\//, // extraction scratch
        /^valorant-cache\//, // extractor keys
        /^index\//, // asset index database and JSON cache
        /^server-maps\//, // game server collision
        /^content\/(audio|maps|viewmodels|agents\/weapon-)/, // rebuilt by the importer from shipped sources
        /^media\/ambience\/[a-z]+\/_wem\//, // raw Wwise extracts behind the decoded clips
        /^media\/audio\/match-flow\//, // not loaded by the client yet
        /^aim-viewmodel\/gaia-vandal-blue\./, // not in the skin registry
    ];
    const unaccounted = readdirSync(root, { recursive: true, withFileTypes: true })
        .filter(entry => entry.isFile())
        .map(entry => relative(root, join(entry.parentPath, entry.name)).split(sep).join('/'))
        .filter(path => !shipped.has(path) && !localOnly.some(rule => rule.test(path)));
    if (unaccounted.length) {
        throw new Error(`Local assets neither shipped nor listed as local only:\n${unaccounted.join('\n')}`);
    }
    const ffmpeg = ffmpegPath(dirname(root));
    const vorbis = join(stage, 'ambience.ogg');
    for (const path of ambience) {
        execFileSync(ffmpeg, ['-nostdin', '-loglevel', 'error', '-y', '-i', join(root, path),
            '-map_metadata', '-1', '-c:a', 'libvorbis', '-q:a', '5', '-fflags', '+bitexact', vorbis]);
        files.push(add('data/overrides/' + path.replace(/\.wav$/, '.ogg'), vorbis));
    }
    return files;
}

function collect(stage, key, previousLauncher) {
    const client = artifact('aimval-engine.exe');
    const importer = artifact('aimval_import.exe');
    if (!keepSetup) {
        const setup = artifact('AimValSetup.exe');
        if (statSync(setup).size >= 2_000_000) throw new Error('Setup exceeds 2 MB');
        copyFileSync(setup, join(stage, 'AimValSetup.exe'));
    }

    const blobs = join(stage, 'blobs');
    mkdirSync(blobs);
    function add(path, source) {
        const sha256 = hash(source);
        const file = { path, size: statSync(source).size, sha256 };
        copyFileSync(source, join(blobs, sha256));
        return file;
    }
    const files = [add('aimval-engine.exe', client), add('aimval_import.exe', importer)];
    if (!process.env.VCToolsRedistDir) throw new Error('MSVC redistributable directory is unset');
    const crt = join(process.env.VCToolsRedistDir, 'x64', 'Microsoft.VC143.CRT');
    const runtime = new Map();
    for (const directory of new Set([dirname(client), dirname(importer), crt])) {
        for (const name of readdirSync(directory)) {
            if (!name.toLowerCase().endsWith('.dll')) continue;
            const source = join(directory, name);
            const previous = runtime.get(name.toLowerCase());
            if (previous && hash(previous.source) !== hash(source)) {
                throw new Error(`Conflicting runtime DLL: ${name}`);
            }
            runtime.set(name.toLowerCase(), { name, source });
        }
    }
    for (const { name, source } of runtime.values()) files.push(add(name, source));
    for (const path of git(repo, ['ls-files', '-z', '--', 'data']).split('\0').filter(Boolean)) {
        files.push(add(path, join(repo, path)));
    }
    if (channel === 'dev' && !skipContent) files.push(...devAssets(add, stage));
    const screens = 'game/screens/documents/';
    for (const path of git(repo, ['ls-files', '-z', '--', screens]).split('\0').filter(Boolean)) {
        files.push(add('data/ui/screens/' + path.slice(screens.length), join(repo, path)));
    }
    const inventory = JSON.parse(readFileSync(join(repo, 'docs/parity/inventory.json')));
    const upstream = content(inventory);
    // Import every pinned viewmodel, as a checkout does; the parity inventory omits the
    // Classic, knife and other default models that loadouts and Duel rounds equip.
    const model = ext => new Set(upstream.files.map(file => new RegExp(
        `^(?:app/site|base)/aim-viewmodel/([^/.]+)\\.${ext}$`).exec(file.path)?.[1]).filter(Boolean));
    const manifests = model('json');
    const pinned = [...model('bin')].filter(id => manifests.has(id));
    const ids = new Set(pinned.length ? pinned : inventory.viewmodels.map(model => model.id));
    if (pinned.length) {
        const rules = path => JSON.parse(readFileSync(join(repo, 'data/rulesets', path), 'utf8'));
        const loadout = rules('player-loadout.json');
        const equipped = [loadout.secondaryWeapon, loadout.meleeViewmodel, ...loadout.sidearms,
            ...rules('duels.json').loadouts.flatMap(round => round.weapons)];
        // Frenzy has no viewmodel in the pinned upstream either.
        const missing = equipped.filter(weapon => weapon !== 'frenzy' &&
            !ids.has(weapon === 'vandal' ? 'default-vandal' : weapon));
        if (missing.length) throw new Error(`Equippable weapons lack viewmodels: ${missing.join(', ')}`);
    }
    const viewmodels = join(stage, 'viewmodels.json');
    writeFileSync(viewmodels, JSON.stringify([...ids].sort()));
    files.push(add('data/viewmodels.json', viewmodels));
    const notesFile = readFileSync(join(repo, 'PATCH_NOTES.md'), 'utf8');
    const notes = notesFile.match(/^## Next release\s*\r?\n([\s\S]*?)(?=^## |$(?![\s\S]))/m);
    if (!notes) throw new Error('PATCH_NOTES.md is missing the Next release section');
    const base = JSON.parse(readFileSync(join(repo, 'vcpkg.json')))['version-string'];
    const id = git(repo, ['rev-parse', '--short=12', 'HEAD']);
    const revision = localRoot && localRevision ? `.${localRevision}` : '';
    if (revision) {
        const marker = join(stage, 'local-revision.json');
        writeFileSync(marker, JSON.stringify({ revision: localRevision }));
        files.push(add('data/local-revision.json', marker));
    }
    const version = channel === 'dev' ? `${base}-dev.${id}${revision}` : `${base}+${id}${revision}`;
    return seal({
        version,
        launcher: previousLauncher ?? add('AimValLauncher.exe', artifact('AimValLauncher.exe')),
        files,
        content: upstream,
        notes: notes[1].trim(),
    }, key);
}

function userEnv(name) {
    const value = process.env[name];
    if (!value) throw new Error(`Missing ${name} user environment variable`);
    return value;
}

function remote(stage) {
    const user = userEnv('BAMBOOZ_DEPLOY_USER');
    const host = userEnv('BAMBOOZ_DEPLOY_HOST');
    if (!/^[a-z_][a-z0-9_-]*$/i.test(user) || !/^[a-z0-9][a-z0-9.-]*$/i.test(host)) {
        throw new Error('Invalid deployment user or host');
    }
    const login = `${user}@${host}`;
    const sshKey = userEnv('BAMBOOZ_DEPLOY_KEY');
    const flags = ['-o', 'BatchMode=yes', '-i', sshKey];
    const root = '/var/www/aimval';
    const slot = `${root}/.publish-lock`;
    const ssh = command => execFileSync('ssh', [...flags, login, command], { encoding: 'utf8' });
    const upload = (sources, path) => execFileSync('scp', [...flags,
        ...sources, `${login}:${path}`], { cwd: stage });
    ssh(`mkdir ${slot}`);
    return {
        read(path) {
            const encoded = ssh(`if test -f ${root}/${path}; then base64 -w0 ${root}/${path}; fi`);
            return encoded ? Buffer.from(encoded, 'base64') : undefined;
        },
        apply(publicKey) {
            ssh(`mkdir ${slot}/blobs`);
            const have = new Set(ssh(
                `if test -d ${root}/blobs; then ls -1 ${root}/blobs; fi`).trim().split('\n'));
            const candidates = join(stage, 'blobs');
            const missing = existsSync(candidates) ? readdirSync(candidates)
                .filter(name => !have.has(name)).map(name => 'blobs/' + name) : [];
            for (let i = 0; i < missing.length; i += 50) {
                upload(missing.slice(i, i + 50), `${slot}/blobs/`);
            }
            const sources = ['manifest.json', 'channels.json', 'deploy.mjs', 'signatures.mjs'];
            if (existsSync(join(stage, 'AimValSetup.exe'))) sources.push('AimValSetup.exe');
            upload(sources, `${slot}/`);
            console.log(ssh(
                `node ${slot}/deploy.mjs deploy ${root} ${publicKey} ${slot} ${channel}`).trim());
        },
        close() { ssh(`rm -rf -- ${slot}`); },
    };
}

function local(path, stage) {
    mkdirSync(path, { recursive: true });
    const lock = join(path, '.publish-lock');
    mkdirSync(lock);
    return {
        read: name => readOptional(path, name),
        apply: publicKey => deploy(path, stage, channel, publicKey),
        close: () => rmSync(lock, { recursive: true }),
    };
}

function keyForPublish() {
    if (localRoot) {
        const path = join(scratch, 'aimval-release-test.pem');
        if (!existsSync(path)) generate(path, true);
        return createPrivateKey(readFileSync(path));
    }
    if (!realKey) throw new Error('Production installer public key is unset');
    const path = realpathSync(userEnv('AIMVAL_SIGNING_KEY'));
    const rel = relative(repo, path);
    if (!isAbsolute(rel) && rel !== '..' && !rel.startsWith('..' + sep)) {
        throw new Error('Production signing key must be outside the repo');
    }
    const key = createPrivateKey(readFileSync(path));
    if (key.asymmetricKeyType !== 'ed25519' || publicHex(key) !== realKey) {
        throw new Error('Signing key does not match the built-in public key');
    }
    return key;
}

function publish(stage) {
    const key = keyForPublish();
    const publicKey = publicHex(key);
    const destination = localRoot ? local(localRoot, stage) : remote(stage);
    try {
        const existing = destination.read('channels.json');
        const index = existing ? open(existing, publicKey) : {};
        let bytes;
        if (promote !== '-') {
            const stored = metadata.filter(path => path.startsWith('dev/'))
                .map(path => destination.read(path)).filter(Boolean);
            bytes = stored.find(envelope => open(envelope, publicKey).version === promote);
            if (!bytes) throw new Error(`No retained Dev manifest for ${promote}`);
        } else {
            let previousLauncher;
            if (keepLauncher) {
                const existingDev = destination.read('dev/manifest.json');
                if (channel !== 'dev' || !existingDev) {
                    throw new Error('Publish the Dev launcher before keeping it.');
                }
                const previous = open(existingDev, publicKey);
                previousLauncher = previous.launcher;
                if (!previousLauncher) throw new Error('Dev manifest lacks a launcher.');
                if (!localRoot) {
                    const publishedCommit = /-dev\.([a-f0-9]{12})$/.exec(previous.version)?.[1];
                    if (!publishedCommit) throw new Error('Dev version lacks a Git commit.');
                    const head = git(repo, ['rev-parse', '--short=12', 'HEAD']);
                    if (head === publishedCommit) {
                        console.log(`Dev ${previous.version} is already published.`);
                        return;
                    }
                    git(repo, ['merge-base', '--is-ancestor', publishedCommit, 'HEAD']);
                }
            }
            bytes = collect(stage, key, previousLauncher);
        }
        const manifest = open(bytes, publicKey);
        checkReleaseFiles(manifest);
        const { version } = manifest;
        index[channel] = version;
        writeFileSync(join(stage, 'manifest.json'), bytes);
        const signedIndex = seal(index, key);
        writeFileSync(join(stage, 'channels.json'), signedIndex);
        for (const name of ['deploy.mjs', 'signatures.mjs']) {
            copyFileSync(new URL(name, import.meta.url), join(stage, name));
        }
        destination.apply(publicKey);
        if (!destination.read(`${channel}/manifest.json`)?.equals(bytes) ||
            !destination.read('channels.json')?.equals(signedIndex)) {
            throw new Error('Published metadata failed readback');
        }
        console.log(`Published ${channel} ${version} with public key ${publicKey}`);
    } finally {
        destination.close();
    }
}

if (channel === 'prepare') {
    console.log(publicHex(keyForPublish()));
} else {
    const stage = mkdtempSync(join(scratch, 'aimval-publish-'));
    try {
        publish(stage);
    } finally {
        rmSync(stage, { recursive: true });
    }
}
