import { readFileSync } from 'node:fs';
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

async function discordExchange({ code, verifier, redirectUri }) {
    const body = new URLSearchParams({
        client_id: process.env.DISCORD_CLIENT_ID,
        client_secret: process.env.DISCORD_CLIENT_SECRET,
        grant_type: 'authorization_code',
        code,
        redirect_uri: redirectUri,
        code_verifier: verifier
    });
    const response = await fetch('https://discord.com/api/oauth2/token', {
        method: 'POST',
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
        body
    });
    if (!response.ok) return null;
    const token = await response.json();
    if (typeof token.access_token !== 'string') return null;
    const profile = await fetch('https://discord.com/api/users/@me', {
        headers: { Authorization: `Bearer ${token.access_token}` }
    });
    if (!profile.ok) return null;
    const user = await profile.json();
    if (typeof user.id !== 'string') return null;
    return { id: user.id, name: user.global_name || user.username };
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
    exchange: clientId && clientSecret ? discordExchange : null
});

workshop.server.once('error', () => {
    console.error('AimVal workshop could not listen');
    process.exitCode = 1;
});
workshop.server.once('listening', () => {
    console.log(`AimVal workshop ready on HTTP port ${workshop.server.address().port}`);
});
workshop.listen(Number(process.env.PORT ?? 7411));
