// Loopback fixture for main-menu captures. Run after tools/game-guard.mjs.
import { once } from 'node:events';
import { createLobby } from './lobby.mjs';

const mode = process.argv[2] ?? 'listed';
if (!['listed', 'empty'].includes(mode)) throw new Error('Expected listed or empty');
const lobby = createLobby({
    secret: 'loopback menu fixture with no real game server',
    address: '127.0.0.1',
    gamePort: 7000,
    stateDirectory: '',
    create: async () => '1'.padStart(32, '0'),
    status: async () => ({
        active: true, mapGeneration: 1,
        seats: [{ wins: 8, losses: 3, draws: 0 }, { wins: 3, losses: 8, draws: 0 }]
    })
});
lobby.listen(7410);
await once(lobby.server, 'listening');
const url = 'http://127.0.0.1:7410/aimval/lobby';
const party = async body => {
    const response = await fetch(url + '/party', { method: 'POST', body: JSON.stringify(body) });
    if (!response.ok) throw new Error(await response.text());
    return response.json();
};
if (mode === 'listed') {
    const host = (name, map, weapon) => party({ op: 'host', name, map, weapon });
    const { code, ticket } = await host('Player', 'ascent', 'vandal');
    const other = await party({ op: 'join', code, name: 'Jordan' });
    await party({ op: 'update', code, ticket, name: 'Player', ready: true });
    await party({ op: 'update', code, ticket: other.ticket, name: 'Jordan', ready: true });
    await party({ op: 'poll', code, ticket });
    await host('Jordan', 'ascent', 'vandal');
    await host('Alex', 'bind', 'ghost');
    await host('Casey', 'haven', 'phantom');
    setTimeout(() => host('Taylor', 'split', 'sheriff').catch(error => console.error(error)), 12000);
}
console.log(url);
