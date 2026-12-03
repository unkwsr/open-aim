import { createSocket } from 'node:dgram';

const target = /^([^:\s]+):(\d+)$/.exec(process.argv[2] ?? '');
const port = Number(target?.[2]);

if (process.argv.length !== 3 || !target || port < 1 || port > 65535) {
    console.error('Usage: node tools/server/status.mjs <host:port>');
    process.exit(1);
}

const socket = createSocket('udp4');
let finished = false;
function finish(message, failed = false) {
    if (finished) return;
    finished = true;
    clearTimeout(timer);
    socket.close();
    if (failed) {
        console.error(message);
        process.exitCode = 1;
    } else {
        console.log(message);
    }
}

const timer = setTimeout(() => finish('AimVal status query timed out after 3 seconds', true), 3000);
socket.on('error', error => {
    if (error.code !== 'ECONNREFUSED') finish(error.message, true);
});
socket.on('message', reply => finish(reply.toString('utf8')));
const request = Buffer.alloc(1024);
request.write('AIMVAL_STATUS v1', 'ascii');
socket.connect(port, target[1], () => socket.send(request));
