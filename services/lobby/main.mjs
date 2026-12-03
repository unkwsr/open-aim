import { createLobby } from './lobby.mjs';

try {
    const lobby = createLobby({
        secret: process.env.AIMVAL_LOBBY_SECRET,
        address: process.env.AIMVAL_GAME_ADDRESS,
        gamePort: Number(process.env.AIMVAL_GAME_PORT ?? '7000'),
        adminHost: process.env.AIMVAL_ADMIN_HOST,
        adminPort: process.env.AIMVAL_ADMIN_PORT === undefined
            ? undefined : Number(process.env.AIMVAL_ADMIN_PORT)
    });
    const port = Number(process.env.PORT ?? '7410');
    lobby.server.once('error', () => {
        console.error('AimVal lobby could not listen');
        process.exitCode = 1;
    });
    lobby.server.once('listening', () => {
        console.log(`AimVal lobby ready on HTTP port ${lobby.server.address().port}`);
    });
    lobby.listen(port);
} catch {
    console.error('Invalid AimVal lobby configuration');
    process.exitCode = 1;
}
