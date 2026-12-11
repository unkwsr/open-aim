export function holoflareFormAfter(event, seconds, fallback = 'standard') {
  const form = event?.holoflareForm;
  if (!form) return fallback;
  if (event.holoflareHitAt == null || seconds < event.holoflareHitAt) return form;
  return form === 'alien' ? 'standard' : 'alien';
}

export function tagHoloflareEvents(events, equipForm, lightHitSeconds, heavyHitSeconds) {
  for (let i = 0; i < events.length; i++) {
    const event = events[i];
    if (event.holoflareForm) continue;
    // Keep the starting stance on the event so playback and audio agree during recovery.
    event.holoflareForm = holoflareFormAfter(events[i - 1], event.at, equipForm);
    if (!event.inspect) {
      event.holoflareHitAt = event.at + (event.heavy ? heavyHitSeconds : lightHitSeconds);
    }
  }
}

export function pickHoloflareMontage(pack, event) {
  if (event.holoflareForm !== 'alien') return undefined;
  if (event.inspect) return pack.named.alienInspect;
  if (event.heavy) return pack.named.alienHeavy;
  return pack.named['alienAttack' + ((event.combo ?? 0) % 3 + 1)];
}
