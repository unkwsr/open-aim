import { execFileSync } from 'node:child_process';
import { randomInt } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, renameSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

export const CODE_ALPHABET = 'ABCDEFGHJKMNPQRSTUVWXYZ23456789';
export const CODE_LENGTH = 8;
export const NGINX_INCLUDE_PATH = '/etc/nginx/aimval-dev-access.conf';
export const STATE_JSON_PATH = '/opt/aimval/dev-access.json';

export function generateCode() {
    let code = '';
    for (let i = 0; i < CODE_LENGTH; ++i) {
        code += CODE_ALPHABET[randomInt(0, CODE_ALPHABET.length)];
    }
    return code;
}

export function formatNginxInclude(code) {
    if (!/^[A-Z0-9]{8}$/.test(code)) {
        throw new Error('Invalid dev access code format');
    }
    return `"${code}" 1;\n`;
}

function writeAtomic(path, contents) {
    mkdirSync(dirname(path), { recursive: true });
    const tmp = `${path}.${process.pid}.${Date.now()}.tmp`;
    try {
        writeFileSync(tmp, contents, 'utf8');
        renameSync(tmp, path);
    } finally {
        rmSync(tmp, { force: true });
    }
}

export function runLocal(command, root, now = new Date()) {
    const rootDir = resolve(root);
    const nginxFile = join(rootDir, 'etc', 'nginx', 'aimval-dev-access.conf');
    const stateFile = join(rootDir, 'opt', 'aimval', 'dev-access.json');
    if (command === 'show') {
        if (!existsSync(stateFile)) {
            throw new Error(`Dev access state not found at ${stateFile}`);
        }
        const doc = JSON.parse(readFileSync(stateFile, 'utf8'));
        if (!doc.code) throw new Error('Dev access state is missing code');
        return doc.code;
    }
    if (command === 'rotate') {
        const code = generateCode();
        const rotatedAt = now.toISOString();
        writeAtomic(nginxFile, formatNginxInclude(code));
        writeAtomic(stateFile, JSON.stringify({ code, rotatedAt }, null, 2) + '\n');
        return code;
    }
    throw new Error('Expected command: show or rotate');
}

function userEnv(name) {
    const value = process.env[name];
    if (!value) throw new Error(`Missing ${name} user environment variable`);
    return value;
}

function runRemote(command) {
    const user = userEnv('BAMBOOZ_DEPLOY_USER');
    const host = userEnv('BAMBOOZ_DEPLOY_HOST');
    if (!/^[a-z_][a-z0-9_-]*$/i.test(user) || !/^[a-z0-9][a-z0-9.-]*$/i.test(host)) {
        throw new Error('Invalid deployment user or host');
    }
    const sshKey = userEnv('BAMBOOZ_DEPLOY_KEY');
    const login = `${user}@${host}`;
    const flags = ['-o', 'BatchMode=yes', '-i', sshKey];
    const ssh = (remoteCmd, input) => execFileSync('ssh', [...flags, login, remoteCmd], {
        encoding: 'utf8',
        input,
    });

    if (command === 'show') {
        const raw = ssh(`cat ${STATE_JSON_PATH}`);
        const doc = JSON.parse(raw);
        if (!doc.code) throw new Error('Dev access state is missing code');
        return doc.code;
    }
    if (command === 'rotate') {
        const code = generateCode();
        const rotatedAt = new Date().toISOString();
        const nginxContent = formatNginxInclude(code);
        const jsonContent = JSON.stringify({ code, rotatedAt }, null, 2) + '\n';
        const script = [
            'set -eu',
            `nginx_tmp=$(mktemp ${NGINX_INCLUDE_PATH}.XXXXXX)`,
            `cat > "$nginx_tmp" <<'EOF_NGINX'\n${nginxContent}EOF_NGINX`,
            `chmod 644 "$nginx_tmp"`,
            `mv "$nginx_tmp" ${NGINX_INCLUDE_PATH}`,
            `mkdir -p $(dirname ${STATE_JSON_PATH})`,
            `json_tmp=$(mktemp ${STATE_JSON_PATH}.XXXXXX)`,
            `cat > "$json_tmp" <<'EOF_JSON'\n${jsonContent}EOF_JSON`,
            `chmod 644 "$json_tmp"`,
            `mv "$json_tmp" ${STATE_JSON_PATH}`,
            'sudo -n nginx -t',
            'sudo -n systemctl reload nginx || sudo -n nginx -s reload',
        ].join('\n');
        ssh('sh -s', script);
        return code;
    }
    throw new Error('Expected command: show or rotate');
}

export function parseArgs(argv) {
    let command = '';
    let root = '';
    for (let i = 0; i < argv.length; ++i) {
        const arg = argv[i];
        if (arg === '--root') {
            if (++i >= argv.length) throw new Error('Missing value for --root');
            root = argv[i];
        } else if (!command && (arg === 'show' || arg === 'rotate')) {
            command = arg;
        } else {
            throw new Error(`Unexpected argument: ${arg}`);
        }
    }
    if (!command) throw new Error('Usage: dev-access.mjs <show|rotate> [--root <dir>]');
    return { command, root };
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
    const { command, root } = parseArgs(process.argv.slice(2));
    const code = root ? runLocal(command, root) : runRemote(command);
    console.log(code);
}
