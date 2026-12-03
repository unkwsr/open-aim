import { createServer } from 'node:http';
import { appendFileSync, existsSync, readFileSync, unlinkSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const [, , site, control] = process.argv;
const server = createServer((req, res) => {
    const name = req.url.slice(1);
    if (!/^(channels\.json|(dev|live)\/manifest\.json|blobs\/[a-f0-9]{64})$/.test(name)) {
        res.writeHead(404).end();
        return;
    }
    const path = join(site, name);
    if (!existsSync(path)) {
        res.writeHead(404).end();
        return;
    }
    const range = req.headers.range ?? '';
    appendFileSync(join(control, 'requests.log'), name + ' ' + range + '\n');
    const bytes = readFileSync(path);
    const offset = range ? Number(/^bytes=(\d+)-$/.exec(range)?.[1]) : 0;
    if (!Number.isInteger(offset) || offset >= bytes.length) {
        res.writeHead(416, { 'Content-Range': 'bytes */' + bytes.length }).end();
        return;
    }
    const headers = { 'Content-Length': bytes.length - offset };
    if (offset) headers['Content-Range'] =
        'bytes ' + offset + '-' + (bytes.length - 1) + '/' + bytes.length;
    res.writeHead(offset ? 206 : 200, headers);
    const interrupt = join(control, 'interrupt.txt');
    if (!offset && existsSync(interrupt) && name === readFileSync(interrupt, 'utf8').trim()) {
        unlinkSync(interrupt);
        res.write(bytes.subarray(0, Math.floor(bytes.length / 2)));
        setTimeout(() => res.destroy(), 200);
    } else if (name === 'channels.json' && existsSync(join(control, 'slow.txt'))) {
        setTimeout(() => res.end(bytes), 5000);
    } else {
        res.end(bytes.subarray(offset));
    }
});
server.listen(0, '127.0.0.1', () => {
    writeFileSync(join(control, 'port.txt'), String(server.address().port));
});
