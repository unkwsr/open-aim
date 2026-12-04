import { queryGameStatus } from './game-status.mjs';

const target = /^([^:\s]+):(\d+)$/.exec(process.argv[2] ?? '');
const port = Number(target?.[2]);

if (process.argv.length !== 3 || !target || port < 1 || port > 65535) {
    console.error('Usage: node tools/server/status.mjs <host:port>');
    process.exit(1);
}

try {
    console.log(await queryGameStatus(target[1], port));
} catch (error) {
    console.error(error.message);
    process.exitCode = 1;
}
