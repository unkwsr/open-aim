import { readFile, readdir, unlink } from 'node:fs/promises';
import { join, resolve } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import { pathToFileURL } from 'node:url';

const flagFile = /^[0-9a-f]{32}-[1-9][0-9]{0,9}-[1-9][0-9]{0,9}-[01]\.json$/;
const mapId = /^[a-z0-9]{1,32}$/;

export async function forwardFlags({ outbox, endpoint, key, fetchFlag = fetch }) {
  const target = new URL(endpoint);
  const loopback = ['127.0.0.1', '[::1]'].includes(target.hostname);
  if (!['http:', 'https:'].includes(target.protocol) || (!loopback && target.protocol !== 'https:') ||
      target.username || target.password || target.search || target.hash ||
      !target.pathname.endsWith('/') || !key) {
    throw new Error('Flag delivery needs a loopback or HTTPS dashboard endpoint and service key');
  }
  const queued = await readdir(outbox, { withFileTypes: true }).catch(error => {
    if (error.code === 'ENOENT') return [];
    throw error;
  });
  const pending = queued.filter(entry => entry.isFile() && flagFile.test(entry.name));
  const counts = { delivered: 0, pending: 0 };
  for (let first = 0; first < pending.length; first += 8) {
    await Promise.all(pending.slice(first, first + 8).map(async ({ name }) => {
      const path = join(outbox, name);
      try {
        const flag = JSON.parse(await readFile(path, 'utf8'));
        if (name !== flag.id + '.json' || !mapId.test(flag.map))
          throw new Error('Invalid flag identity');
        const reply = await fetchFlag(new URL(flag.map + '/flag', target), {
          method: 'POST', redirect: 'error', signal: AbortSignal.timeout(4000),
          headers: { 'content-type': 'application/json', 'x-dashboard-key': key },
          body: JSON.stringify(flag)
        });
        if (!reply.ok || (await reply.json()).delivered !== true)
          throw new Error('Website did not acknowledge the flag');
        await unlink(path);
        ++counts.delivered;
      } catch (error) {
        if (error.code !== 'ENOENT') ++counts.pending;
      }
    }));
  }
  return counts;
}

async function main() {
  const endpoint = process.env.AIMVAL_FLAG_ENDPOINT;
  const keyFile = process.env.AIMVAL_FLAG_KEY_FILE;
  if (!endpoint || !keyFile) throw new Error('Set AIMVAL_FLAG_ENDPOINT and AIMVAL_FLAG_KEY_FILE');
  const outbox = resolve(process.env.AIMVAL_FLAG_OUTBOX || 'duel-flag-outbox');
  const key = (await readFile(keyFile, 'utf8')).trim();
  do {
    const result = await forwardFlags({ outbox, endpoint, key });
    if (result.delivered || result.pending) console.log(result);
    if (process.argv.includes('--once')) break;
    await delay(5000);
  } while (true);
}

if (process.argv[1] && import.meta.url === pathToFileURL(resolve(process.argv[1])).href) {
  main().catch(error => {
    console.error(error.message);
    process.exitCode = 1;
  });
}
