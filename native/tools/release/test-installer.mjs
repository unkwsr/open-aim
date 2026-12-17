import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { createHash, createPrivateKey } from 'node:crypto';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { join } from 'node:path';
import { checkReleaseFiles } from './deploy.mjs';
import { generate, publicHex } from './keygen.mjs';
import { seal } from './signatures.mjs';

const [, , exe, scratch] = process.argv;
mkdirSync(scratch, { recursive: true });
const root = mkdtempSync(join(scratch, 'installer-test-'));
const keyFile = join(root, 'test.pem');
const payload = Buffer.alloc(2 * 65536, 65);
payload.fill(66, 65536);
const version = '0.1.0';
let requests = 0;
let resumeBuildRequests = 0;
const devAccessRequests = [];
const repairFiles = new Map();
const server = createServer((request, response) => {
    const access = request.headers['x-aimval-key'];
    const devAccess = request.headers['x-aimval-access'];
    if (access === 'fixture-access-key' && devAccess !== undefined) {
        response.writeHead(400).end();
        return;
    }
    if (access === 'fixture-dev-access-key') {
        if (devAccess !== 'DEV12345') {
            response.writeHead(403).end();
            return;
        }
        devAccessRequests.push(request.url);
    } else if (access !== 'fixture-access-key' && access !== 'fixture-resume-key') {
        response.writeHead(403).end();
        return;
    }
    if (access === 'fixture-resume-key' && request.url.startsWith('/blobs/')) {
        ++resumeBuildRequests;
        if (existsSync(join(root, 'deny-resume-blobs'))) {
            response.writeHead(503).end();
            return;
        }
    }
    if (repairFiles.has(request.url)) {
        response.writeHead(200).end(repairFiles.get(request.url));
        return;
    }
    ++requests;
    if (requests === 1 && !request.headers.range) {
        response.writeHead(200, { 'Content-Length': payload.length });
        response.write(payload.subarray(0, 65536), () => {
            setTimeout(() => response.destroy(), 150);
        });
    } else if (requests === 3 && !request.headers.range) {
        response.writeHead(200, { 'Content-Length': payload.length });
        response.write(payload.subarray(0, 65536));
        const finish = setTimeout(() => response.end(payload.subarray(65536)), 1000);
        response.once('close', () => clearTimeout(finish));
    } else if ((requests === 2 || requests === 4) && request.headers.range === 'bytes=65536-') {
        response.writeHead(206, {
            'Content-Length': 65536,
            'Content-Range': 'bytes 65536-131071/131072',
        }).end(payload.subarray(65536));
    } else {
        response.writeHead(400).end();
    }
});
try {
    assert.throws(() => generate(keyFile, false), /outside the repo/);
    const keyHex = generate(keyFile, true);
    assert.throws(() => generate(keyFile, true), { code: 'EEXIST' });
    const key = createPrivateKey(readFileSync(keyFile));
    assert.equal(publicHex(key), keyHex);
    const doc = {
        version,
        files: [{
            path: 'data/test.txt', size: payload.length,
            sha256: createHash('sha256').update(payload).digest('hex'),
        }],
        content: {
            upstreamCommit: 'a'.repeat(40),
            files: [{
                path: 'app/site/test.txt', size: payload.length,
                gitBlob: createHash('sha1').update(`blob ${payload.length}\0`)
                    .update(payload).digest('hex'),
            }],
        },
        notes: '',
    };
    writeFileSync(join(root, 'public'), keyHex);
    writeFileSync(join(root, 'manifest'), seal(doc, key));
    writeFileSync(join(root, 'channels'), seal({ dev: version }, key));
    const testBinary = readFileSync(exe);
    const hash = createHash('sha256').update(testBinary).digest('hex');
    const testFile = { size: testBinary.length, sha256: hash };
    repairFiles.set('/channels.json', seal({ live: 'repair-fixture', dev: 'resume-fixture' }, key));
    const repair = {
        version: 'repair-fixture',
        launcher: { ...testFile, path: 'AimValLauncher.exe' },
        files: ['aimval-engine.exe', 'aimval_import.exe'].map(path => ({ ...testFile, path })),
        content: { upstreamCommit: 'a'.repeat(40), files: [] },
        notes: '',
    };
    repairFiles.set('/live/manifest.json', seal(repair, key));
    repairFiles.set('/dev/manifest.json', seal({
        ...repair,
        version: 'resume-fixture',
        content: { ...doc.content, upstreamCommit: 'b'.repeat(40) },
    }, key));
    writeFileSync(join(root, 'content-fixture'), payload);
    repairFiles.set(`/blobs/${hash}`, testBinary);
    for (const [name, path] of Object.entries({
        traversal: 'data/../escape', doubleDot: 'data/bad..name', absolute: '/root', drive: 'C:/x',
        backslash: 'data\\escape', reserved: 'data/COM1.txt',
    })) {
        writeFileSync(join(root, name), seal({
            ...doc, files: [{ ...doc.files[0], path }],
        }, key));
    }
    checkReleaseFiles(doc);
    for (const [name, path] of Object.entries({
        driver: 'data/test.SYS', extractor: 'data/extract.exe', tools: 'tools/extract.ps1',
    })) {
        const rejected = { ...doc, files: [{ ...doc.files[0], path }] };
        assert.throws(() => checkReleaseFiles(rejected), /Disallowed release file/);
        writeFileSync(join(root, name), seal(rejected, key));
    }
    server.listen(0, '127.0.0.1');
    await once(server, 'listening');
    const child = spawn(exe, [root, `http://127.0.0.1:${server.address().port}/payload`],
        { stdio: 'inherit', windowsHide: true });
    const [code] = await once(child, 'exit');
    assert.equal(code, 0);
    assert.equal(requests, 4);
    assert.equal(resumeBuildRequests, 1);
    assert.ok(devAccessRequests.includes('/channels.json'));
    assert.ok(devAccessRequests.includes('/dev/manifest.json'));
    assert.ok(devAccessRequests.includes(`/blobs/${hash}`));
} finally {
    if (server.listening) await new Promise(resolve => server.close(resolve));
    rmSync(root, { recursive: true });
}
