import { createHash, randomUUID } from 'node:crypto';
import {
    copyFileSync, existsSync, mkdirSync, readFileSync, readdirSync, renameSync, rmSync,
    statSync, writeFileSync,
} from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { open } from './signatures.mjs';

export const channels = ['dev', 'live'];
const manifestPath = channel => `${channel}/manifest.json`;
const previousPath = channel => `${channel}/previous.json`;
export const metadata = ['channels.json', ...channels.flatMap(channel =>
    [manifestPath(channel), previousPath(channel)])];

export function atomic(path, fill) {
    mkdirSync(dirname(path), { recursive: true });
    const pending = `${path}.${randomUUID()}.tmp`;
    try {
        fill(pending);
        renameSync(pending, path);
    } finally {
        rmSync(pending, { force: true });
    }
}

export function hash(path) {
    return createHash('sha256').update(readFileSync(path)).digest('hex');
}

export function readOptional(root, path) {
    const full = join(root, path);
    return existsSync(full) ? readFileSync(full) : undefined;
}

export function checkReleaseFiles(doc) {
    for (const file of [...doc.files, ...doc.content.files, ...(doc.launcher ? [doc.launcher] : [])]) {
        const path = file.path.toLowerCase();
        if (/\.sys$|(?:^|\/)tools\/|(?:^|\/)(?:extract-|extract\.(?:dll|exe)$|cue4parse)/.test(path)) {
            throw new Error(`Disallowed release file: ${file.path}`);
        }
    }
}

function fromManifests(manifests, publicKey) {
    const blobs = new Map();
    for (const envelope of manifests.filter(Boolean)) {
        const doc = open(envelope, publicKey);
        checkReleaseFiles(doc);
        for (const file of [...doc.files, ...(doc.launcher ? [doc.launcher] : [])]) {
            if (!/^[a-f0-9]{64}$/.test(file.sha256) ||
                !Number.isSafeInteger(file.size) || file.size < 0) {
                throw new Error('Invalid blob metadata');
            }
            if (blobs.has(file.sha256) && blobs.get(file.sha256) !== file.size) {
                throw new Error('Conflicting blob sizes');
            }
            blobs.set(file.sha256, file.size);
        }
    }
    return blobs;
}

function verifyBlob(path, digest, size) {
    if (statSync(path).size !== size || hash(path) !== digest) {
        throw new Error(`Blob failed verification: ${digest}`);
    }
}

export function verifyRelease(root, publicKey) {
    const index = open(readFileSync(join(root, 'channels.json')), publicKey);
    for (const channel of channels) {
        const current = readOptional(root, manifestPath(channel));
        if (current ? open(current, publicKey).version !== index[channel] : channel in index) {
            throw new Error(`Channel index disagrees with ${channel} manifest`);
        }
    }
    const blobs = fromManifests(metadata.slice(1).map(path => readOptional(root, path)), publicKey);
    for (const [digest, size] of blobs) {
        verifyBlob(join(root, 'blobs', digest), digest, size);
    }
    console.log(`Verified signed channels and manifests, ${blobs.size} blobs`);
    return blobs;
}

export function deploy(root, stage, channel, publicKey) {
    if (!channels.includes(channel)) throw new Error('Unknown publish channel');
    const target = manifestPath(channel);
    const previous = previousPath(channel);
    const incoming = readFileSync(join(stage, 'manifest.json'));
    const indexBytes = readFileSync(join(stage, 'channels.json'));
    const index = open(indexBytes, publicKey);
    const old = readOptional(root, target);
    const retain = old && !old.equals(incoming) ? old : readOptional(root, previous);
    const next = new Map(metadata.slice(1).map(path => [path, readOptional(root, path)]));
    next.set(target, incoming);
    next.set(previous, retain);
    for (const name of channels) {
        const envelope = next.get(manifestPath(name));
        if (envelope ? open(envelope, publicKey).version !== index[name] : name in index) {
            throw new Error('Channel state changed during publish');
        }
    }

    const blobs = fromManifests([...next.values()], publicKey);
    for (const [digest, size] of blobs) {
        const source = join(stage, 'blobs', digest);
        const destination = join(root, 'blobs', digest);
        if (existsSync(source)) {
            verifyBlob(source, digest, size);
            if (!existsSync(destination) || hash(destination) !== digest) {
                atomic(destination, path => copyFileSync(source, path));
            }
        }
        verifyBlob(destination, digest, size);
    }
    const setup = join(stage, 'AimValSetup.exe');
    if (existsSync(setup)) {
        const setupDigest = hash(setup);
        const destination = join(root, 'setup', 'AimValSetup.exe');
        atomic(destination, path => copyFileSync(setup, path));
        if (hash(destination) !== setupDigest) throw new Error('Setup failed readback');
    }
    if (retain) atomic(join(root, previous), path => writeFileSync(path, retain));
    atomic(join(root, target), path => writeFileSync(path, incoming));
    atomic(join(root, 'channels.json'), path => writeFileSync(path, indexBytes));

    verifyRelease(root, publicKey);
    mkdirSync(join(root, 'blobs'), { recursive: true });
    for (const name of readdirSync(join(root, 'blobs'))) {
        if (/^[a-f0-9]{64}$/.test(name) && !blobs.has(name)) {
            rmSync(join(root, 'blobs', name));
        }
    }
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
    const [, , command, root, publicKey, stage, channel] = process.argv;
    if (command === 'verify') verifyRelease(root, publicKey);
    else if (command === 'deploy') deploy(root, stage, channel, publicKey);
    else throw new Error('Expected verify or deploy');
}
