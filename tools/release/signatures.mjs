import { createPublicKey, sign, verify } from 'node:crypto';

export function seal(doc, privateKey) {
    const body = Buffer.from(JSON.stringify(doc, null, 2) + '\n');
    const signature = sign(null, body, privateKey);
    return Buffer.concat([Buffer.from(signature.toString('hex') + '\n'), body]);
}

export function open(envelope, publicHex) {
    const signature = envelope.subarray(0, 128).toString('ascii');
    const body = envelope.subarray(129);
    if (!/^[a-f0-9]{128}$/.test(signature) || envelope[128] !== 10 ||
        !/^[a-f0-9]{64}$/.test(publicHex)) {
        throw new Error('Malformed signature envelope or public key');
    }
    const key = createPublicKey({
        key: { kty: 'OKP', crv: 'Ed25519', x: Buffer.from(publicHex, 'hex').toString('base64url') },
        format: 'jwk',
    });
    if (!verify(null, body, key, Buffer.from(signature, 'hex'))) {
        throw new Error('Manifest signature rejected');
    }
    return JSON.parse(body);
}
