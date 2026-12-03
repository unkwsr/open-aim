import { readFileSync } from 'node:fs';
import { createDiscordExchange } from './discord.mjs';
import { createWorkshop } from './workshop.mjs';

function allowedMaps() {
    const configured = process.env.WORKSHOP_MAPS;
    if (configured) {
        return configured.split(',').map(value => value.trim()).filter(Boolean);
    }
    try {
        const data = JSON.parse(readFileSync(new URL('../../data/maps.json', import.meta.url),
            'utf8'));
        return Object.keys(data.maps ?? {});
    } catch {
        return [];
    }
}

const clientId = process.env.DISCORD_CLIENT_ID ?? '';
const clientSecret = process.env.DISCORD_CLIENT_SECRET ?? '';
const workshop = createWorkshop({
    dbPath: process.env.WORKSHOP_DB ?? 'workshop.db',
    maps: allowedMaps(),
    adminToken: process.env.WORKSHOP_ADMIN_TOKEN ?? '',
    discord: {
        clientId,
        clientSecret,
        redirectUri: process.env.DISCORD_REDIRECT_URI ??
            'http://127.0.0.1:7420/api/local/workshop/oauth/callback'
    },
    exchange: clientId && clientSecret
        ? createDiscordExchange({ clientId, clientSecret })
        : null
});

workshop.server.once('error', () => {
    console.error('AimVal workshop could not listen');
    process.exitCode = 1;
});
workshop.server.once('listening', () => {
    console.log(`AimVal workshop ready on HTTP port ${workshop.server.address().port}`);
});
workshop.listen(Number(process.env.PORT ?? 7411));
