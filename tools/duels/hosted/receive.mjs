import { readFile } from 'node:fs/promises';

try {
  let size = 0;
  const chunks = [];
  for await (const chunk of process.stdin) {
    size += chunk.length;
    if (size > 1024) throw new Error('Scene flag exceeds the request limit.');
    chunks.push(chunk);
  }
  const body = Buffer.concat(chunks).toString('utf8');
  const { map } = JSON.parse(body);
  if (typeof map !== 'string' || !/^[a-z0-9]{1,32}$/.test(map)) {
    throw new Error('Invalid scene flag map.');
  }
  const env = await readFile('/etc/bambooz-dashboard/secrets.env', 'utf8');
  const key = /^DASHBOARD_INGEST_KEY=(.+)$/m.exec(env)?.[1].trim();
  if (!key) throw new Error('Dashboard ingest key unavailable.');
  const response = await fetch(`http://127.0.0.1:8173/internal/duels/${map}/flag`, {
    method: 'POST',
    redirect: 'error',
    headers: { 'content-type': 'application/json', 'x-dashboard-key': key },
    body,
    signal: AbortSignal.timeout(4000)
  });
  if (!response.ok || (await response.json()).delivered !== true) {
    throw new Error(`Dashboard rejected the scene flag (HTTP ${response.status}).`);
  }
} catch (error) {
  console.error(error instanceof SyntaxError ? 'Invalid scene flag JSON.' : error.message);
  process.exitCode = 1;
}
