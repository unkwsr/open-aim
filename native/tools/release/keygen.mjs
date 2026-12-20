import { execFileSync } from 'node:child_process';
import { createPublicKey, generateKeyPairSync } from 'node:crypto';
import { closeSync, openSync, realpathSync, unlinkSync, writeFileSync } from 'node:fs';
import { basename, dirname, join, resolve, relative, isAbsolute, sep } from 'node:path';
import { fileURLToPath } from 'node:url';

export function publicHex(key) {
    const { x } = createPublicKey(key).export({ format: 'jwk' });
    return Buffer.from(x, 'base64url').toString('hex');
}

function inside(root, path) {
    const rel = relative(root, path);
    return rel === '' || (!isAbsolute(rel) && rel !== '..' && !rel.startsWith('..' + sep));
}

export function generate(path, testKey) {
    const repo = realpathSync(fileURLToPath(new URL('../..', import.meta.url)));
    const absolute = resolve(path);
    const parent = realpathSync(dirname(absolute));
    const destination = join(parent, basename(absolute));
    if (testKey ? !inside(join(repo, 'build', 'tmp'), destination) : inside(repo, destination)) {
        throw new Error(testKey ? 'Test keys belong under build/tmp' : 'Key must be outside the repo');
    }
    if (process.platform === 'win32' && /[:. ]$|:/.test(basename(destination))) {
        throw new Error('Invalid key filename');
    }

    const { privateKey } = generateKeyPairSync('ed25519');
    const file = openSync(destination, 'wx', 0o600);
    try {
        if (process.platform === 'win32') {
            // Git Bash puts its own whoami first on PATH.
            const system32 = join(process.env.SystemRoot, 'System32');
            const account = execFileSync(join(system32, 'whoami.exe'), ['/user', '/fo', 'csv', '/nh'],
                { encoding: 'utf8' });
            const sid = account.match(/S-1-[0-9-]+/)?.[0];
            if (!sid) throw new Error('Cannot determine current Windows user SID');
            execFileSync(join(system32, 'icacls.exe'), [destination, '/inheritance:r', '/grant:r', `*${sid}:(F)`],
                { stdio: 'pipe' });
        }
        writeFileSync(file, privateKey.export({ type: 'pkcs8', format: 'pem' }));
    } catch (error) {
        closeSync(file);
        unlinkSync(destination);
        throw error;
    }
    closeSync(file);
    return publicHex(privateKey);
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
    try {
        const [, , path, flag, ...extra] = process.argv;
        if (!path || path.startsWith('--') || (flag && flag !== '--test-key') || extra.length) {
            throw new Error('Usage: node tools/release/keygen.mjs <path> [--test-key]');
        }
        const hex = generate(path, flag === '--test-key');
        console.log(`inline constexpr std::string_view production_public_key = "${hex}";`);
    } catch (error) {
        console.error(error.message);
        process.exitCode = 1;
    }
}
