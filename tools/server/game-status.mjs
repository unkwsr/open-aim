import { createSocket } from 'node:dgram';

const request = Buffer.alloc(1024);
request.write('AIMVAL_STATUS v1', 'ascii');

export async function queryGameStatus(host, port) {
    const socket = createSocket('udp4');
    let timer;
    try {
        return await new Promise((resolve, reject) => {
            const onError = error => {
                if (error && error.code !== 'ECONNREFUSED') reject(error);
            };
            timer = setTimeout(() => reject(new Error(
                'AimVal status query timed out after 3 seconds')), 3000);
            socket.on('error', onError);
            socket.once('message', reply => resolve(reply.toString('utf8')));
            socket.connect(port, host, () => socket.send(request, onError));
        });
    } finally {
        clearTimeout(timer);
        socket.close();
    }
}
