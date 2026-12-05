import { execFileSync } from 'node:child_process';
import { forwardFlags } from '../forward-flags.mjs';

const { AIMVAL_FLAG_OUTBOX: outbox } = process.env;
if (!outbox) throw new Error('Set AIMVAL_FLAG_OUTBOX to the game server outbox.');

const result = await forwardFlags({
  outbox,
  endpoint: 'http://127.0.0.1/internal/duels/',
  key: 'ssh',
  fetchFlag: async (_url, { body }) => {
    execFileSync('/usr/bin/ssh', ['-F', '/etc/aimval-flag-forward/ssh_config', 'aimval-dashboard'], {
      input: body, timeout: 8000, stdio: ['pipe', 'ignore', 'inherit']
    });
    return { ok: true, json: async () => ({ delivered: true }) };
  }
});
if (result.delivered || result.pending) console.log(result);
