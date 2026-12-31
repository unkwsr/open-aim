// Preparation extends the workshop loader; warm restarts use a delayed compact status.
let active = null;
let preparationStatus = { state: 'idle', attempt: 0, label: null };
// Also lets the isolated shell check wait for real readiness, not a DOM guess.
export function getScenarioPreparationStatus() { return { ...preparationStatus }; }
const labels = {'Loading scenario assets':'Preparing assets','Loading map, bots and effects':'Preparing map and bots','Preparing selected weapons':'Preparing loadout','Warming weapon shaders and textures':'Preparing visuals','Finishing GPU preparation':'Finishing up'};
function failReason(msg) {
  const plain = /did not start within/.test(msg) ? 'The game engine took too long to start.'
    : /engine exit|engine error|not connected|pipe/.test(msg) ? 'The game engine closed unexpectedly.'
    : /is missing from|engine is missing|not built/.test(msg) ? 'The game engine file is missing. Run the openVaim setup again.'
    : /is not ported|unknown agent|unknown map/.test(msg) ? 'This drill uses something the game cannot play yet.'
    : /drill not readable/.test(msg) ? 'This drill file could not be read.'
    : /assets did not load|Map pack was not found/i.test(msg) ? 'Game files are missing or damaged. Run the openVaim setup again.'
    : '';
  const tech = msg.replace(/drill "[^"]*": /, '').slice(0, 160);
  return plain ? plain + ' (' + tech + ')' : tech;
}
export function runScenarioLoading(prepare, workshop = null) {
  if (active) return active.promise;
  const controller = new AbortController();
  const previous = document.activeElement;
  const panel = document.createElement('section');
  panel.className = 'aim-scenario-loading ' + (workshop ? 'aim-loading-integrated' : 'aim-loading-compact');
  panel.setAttribute('role', 'status');
  panel.hidden = true;
  // Spinner, timer and the moving current step show the game is still working during long loads.
  panel.innerHTML = `<div class="aim-loading-head"><span class="aim-loading-spinner" aria-hidden="true"></span><div class="aim-loading-title"><small>Loading drill</small><b class="aim-loading-name"></b></div><span class="aim-loading-time" aria-hidden="true">0.0s</span></div><div class="aim-loading-stage" aria-live="polite"></div><div class="aim-loading-track" role="progressbar" aria-label="Preparation stages" aria-valuemin="0" aria-valuemax="4"><i></i><i></i><i></i><i></i></div><div class="aim-loading-note"></div><div class="aim-loading-actions"><span class="aim-loading-key"><kbd>Esc</kbd> to go back</span><button type="button" data-cancel>Back</button><button type="button" data-retry hidden>Retry</button></div>`;
  const stage = panel.querySelector('.aim-loading-stage');
  const track = panel.querySelector('[role=progressbar]');
  const steps = [...track.children];
  const note = panel.querySelector('.aim-loading-note');
  const time = panel.querySelector('.aim-loading-time');
  const kicker = panel.querySelector('.aim-loading-title small');
  const startedAt = performance.now();
  const clock = setInterval(() => {
    if (panel.hidden || panel.classList.contains('is-failed')) return;
    const seconds = (performance.now() - startedAt) / 1000;
    time.textContent = seconds.toFixed(1) + 's';
    note.textContent = seconds > 8 ? 'Still working. The first load of a map takes longer.' : '';
  }, 100);
  const retry = panel.querySelector('[data-retry]');
  const cancel = panel.querySelector('[data-cancel]');
  let resolve, settled = false, reveal;
  const promise = new Promise(r => { resolve = r; });
  const close = ok => {
    if (settled) return;
    settled = true;
    clearTimeout(reveal);
    clearInterval(clock);
    controller.abort();
    if (!ok) preparationStatus = { ...preparationStatus, state: 'cancelled' };
    panel.remove();
    document.removeEventListener('keydown', keys, true);
    workshop?.signal.removeEventListener('abort', aborted);
    active = null;
    if (!workshop && previous?.isConnected) previous.focus?.({ preventScroll: true });
    resolve(ok);
  };
  const aborted = () => close(false);
  const back = () => { close(false); workshop?.cancel?.(); };
  const keys = e => {
    if (panel.hidden) return;
    e.stopImmediatePropagation();
    if (e.key === 'Escape') { e.stopImmediatePropagation(); e.preventDefault(); back(); }
    if (e.key === 'Tab' && !workshop) { e.preventDefault(); (document.activeElement === cancel && !retry.hidden ? retry : cancel).focus(); }
  };
  const report = (label, completed = 0) => {
    if (settled) return;
    const text = labels[label] ?? label;
    preparationStatus = { ...preparationStatus, label, displayLabel: text, completed };
    workshop?.report(text, completed);
    const done = Math.max(0, Math.min(4, completed));
    stage.textContent = text;
    // Drawn by the stylesheet with attr(), where the translator cannot see it.
    const step = 'STEP ' + Math.min(4, done + 1) + ' OF 4';
    stage.dataset.step = window.__aimLang?.t?.(step) ?? step;
    track.setAttribute('aria-valuenow', String(completed));
    steps.forEach((step, i) => { step.className = i < done ? 'is-done' : i === done ? 'is-active' : ''; });
  };
  const attempt = async () => {
    preparationStatus = { state: 'preparing', attempt: preparationStatus.attempt + 1, startedAt: new Date().toISOString(), label: null };
    retry.hidden = true;
    panel.querySelector('.aim-loading-reason')?.remove();
    panel.classList.remove('is-failed');
    kicker.textContent = 'Loading drill';
    report('Loading scenario assets', 0);
    try {
      await prepare(report, controller.signal);
      if (!settled) { preparationStatus = { ...preparationStatus, state: 'ready' }; close(true); }
    } catch (error) {
      if (settled) return;
      if (error?.name === 'AbortError') { back(); return; }
      console.error('Scenario preparation failed', error);
      // Keep diagnostics off the success/gameplay path and preserve the original
      // failure even if disk logging itself fails. Await the write before Retry.
      try {
        await globalThis.__aimDesktop?.logPreparationError?.({
          ...preparationStatus, elapsedMs: performance.now() - startedAt,
          error: { name: String(error?.name ?? 'Error'), message: String(error?.message ?? error), stack: String(error?.stack ?? ''), workerStack: String(error?.workerStack ?? '') },
        });
      } catch (loggingError) { console.warn('Preparation error log could not be saved', loggingError); }
      if (settled) return;
      preparationStatus = { ...preparationStatus, state: 'failed', message: String(error?.message ?? error) };
      clearTimeout(reveal);
      panel.hidden = false;
      panel.classList.add('is-failed');
      kicker.textContent = 'Loading failed';
      stage.textContent = 'Preparation failed. Retry or go back.';
      // fail-reason-v1 (18 Dec 2026): players' screenshots only said "Preparation failed"; show why, in plain words
      // plus the technical message (also saved in diagnostics/preparation-errors).
      const why = document.createElement('small');
      why.className = 'aim-loading-reason';
      why.style.cssText = 'display:block;margin:-6px 0 10px;padding:0;font-size:12px;font-weight:400;line-height:1.35;letter-spacing:0;text-transform:none;opacity:.72;overflow-wrap:anywhere';
      why.textContent = failReason(String(error?.message ?? error));
      panel.querySelector('.aim-loading-reason')?.remove();
      stage.after(why);
      workshop?.report('Preparation failed', 0);
      retry.hidden = false;
      retry.focus();
    }
  };
  cancel.onclick = back;
  retry.onclick = attempt;
  active = { promise };
  if (workshop?.signal.aborted) { close(false); return promise; }
  workshop?.signal.addEventListener('abort', aborted, { once: true });
  document.addEventListener('keydown', keys, true);
  document.body.append(panel);
  // Wait for Vue's resolved workshop layer to paint before using its footer.
  requestAnimationFrame(() => requestAnimationFrame(() => {
    if (settled) return;
    const footer = workshop && document.querySelector('.al-wkload-foot');
    (footer || document.body).append(panel);
    if (footer) panel.hidden = false;
    else reveal = setTimeout(() => {
      if (settled) return;
      panel.classList.remove('aim-loading-integrated');
      panel.classList.add('aim-loading-compact');
      panel.querySelector('.aim-loading-name').textContent = document.querySelector('.al-scene-start-inner > :first-child')?.textContent.trim() ?? '';
      panel.hidden = false;
      if (document.pointerLockElement) document.exitPointerLock();
      cancel.focus();
    }, 250);
    attempt();
  }));
  return promise;
}

export async function prepareWorkshop(workshop) {
  return runScenarioLoading((report, signal) => {
    // Suspense resolves before mounted hooks: look up the engine after painting.
    const preparation = globalThis.__aimDrillPreparation;
    if (!preparation) throw new Error('Drill engine unavailable');
    return preparation.prepare(report, signal);
  }, workshop);
}

export async function prepareSession(session, resume = false) {
  const engine = session.engine.value;
  if (!engine) return false;
  session.mapLoading.value = true;
  try {
    return await runScenarioLoading((report, signal) => resume && engine.prepareResume ? engine.prepareResume(report, signal) : engine.prepareScenario(report, signal));
  } finally {
    session.mapLoading.value = false;
    if (session.engine.value === engine) session.phase.value = resume ? 'paused' : 'idle';
  }
}

export async function finishWarmupGPU(renderer, valid) {
  if (!valid()) throw new DOMException('Preparation cancelled', 'AbortError');
  const gl = renderer.getContext();
  if (gl.isContextLost()) throw new Error('Graphics context lost');
  const fence = gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE, 0);
  if (!fence) throw new Error('Could not create GPU preparation fence');
  gl.flush();
  try {
    for (;;) {
      if (!valid()) throw new DOMException('Preparation cancelled', 'AbortError');
      if (gl.isContextLost()) throw new Error('Graphics context lost');
      const status = gl.clientWaitSync(fence, 0, 0);
      if (status === gl.ALREADY_SIGNALED || status === gl.CONDITION_SATISFIED) return;
      if (status === gl.WAIT_FAILED) throw new Error('GPU preparation failed');
      await new Promise(r => setTimeout(r, 4));
    }
  } finally { gl.deleteSync(fence); }
}
