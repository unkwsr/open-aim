const defaultTimeoutMs = 10_000;

// Discord token and profile calls with a hard timeout. A timeout, network error or a
// non-2xx response all return null so the workshop reports a normal sign in failure.
export function createDiscordExchange({
    clientId,
    clientSecret,
    fetchImpl = fetch,
    timeoutMs = defaultTimeoutMs
} = {}) {
    async function call(url, init) {
        try {
            const response = await fetchImpl(url, {
                ...init,
                signal: AbortSignal.timeout(timeoutMs)
            });
            if (!response.ok) return null;
            return await response.json();
        } catch {
            return null;
        }
    }

    return async function exchange({ code, verifier, redirectUri }) {
        const body = new URLSearchParams({
            client_id: clientId,
            client_secret: clientSecret,
            grant_type: 'authorization_code',
            code,
            redirect_uri: redirectUri,
            code_verifier: verifier
        });
        const token = await call('https://discord.com/api/oauth2/token', {
            method: 'POST',
            headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
            body
        });
        if (!token || typeof token.access_token !== 'string') return null;
        const user = await call('https://discord.com/api/users/@me', {
            headers: { Authorization: `Bearer ${token.access_token}` }
        });
        if (!user || typeof user.id !== 'string') return null;
        return { id: user.id, name: user.global_name || user.username };
    };
}
