// Native bot settings. The drill owns its rank. The player owns one reusable profile.
(() => {
  if (window.__aimBotOptions) return;
  const fields = [
    ["reactionMs", "Fire delay", "ms", "Time from spotting you to being ready to shoot.", "shooting"],
    ["stopMs", "Movement delay", "ms", "Minimum time before braking or starting a sidestep.", "shooting"],
    ["accuracy", "Aim accuracy", "%", "Chance of aiming on target before weapon spread.", "shooting"],
    ["headShare", "Aim at head", "%", "How often bots aim at your head when it’s visible.", "shooting"],
    ["strafeChance", "Strafe chance", "%", "Chance of sidestepping when both moves fit.", "movement"],
    ["stepSpeed", "Strafe speed", "%", "Higher values make bots move sideways faster.", "movement"],
    ["strafeCm", "Step distance", "cm", "How far bots move to the side when space allows.", "movement"],
    ["counterStrafe", "Braking strength", "%", "Higher values make bots stop more sharply after a strafe.", "movement"],
    ["crouchChance", "Crouch chance", "%", "How often bots crouch when both moves are possible.", "crouch"],
    ["crouchDelayMs", "Crouch delay", "ms", "Time from spotting you to starting a full crouch.", "crouch"],
    ["crouchHoldMs", "Stay crouched", "ms", "How long bots stay low before standing up.", "crouch"],
  ];
  const modes = {
    auto: "Bots use the selected rank’s settings. Choose Custom to edit them.",
    custom: "Drag a slider, type a number, or copy all 10 values from a rank.",
    classic: "Bots use the original shooting behavior. Movement options are off.",
  };
  const firstMetric = { shooting: "reactionMs", movement: "strafeCm", crouch: "crouchDelayMs" };
  const category = key => fields.find(([id]) => id === key)[4];
  // Both chance controls edit a single choice in the native profile.
  const valueOf = (data, key) => key === "crouchChance" ? 100 - data.strafeChance : data[key];
  const fmt = (n, unit) => n + (unit === "%" ? "" : " ") + unit;

  function open(code, name, saved, initialMode, save) {
    const previous = document.getElementById("aim-combat");
    if (previous?.open) return;
    previous?.remove();
    const api = window.__aimEnemyRank;
    const state = api.cards.get(code);
    const ranks = api.ranks.filter(r => r.combat);
    const mirror = !!window.__aimRushPicks?.get(code)?.mirror;
    const dlg = document.createElement("dialog");
    dlg.id = "aim-combat";
    dlg.setAttribute("aria-modal", "true");
    dlg.setAttribute("aria-labelledby", "bo-title");
    dlg.innerHTML = `
      <form>
        <header>
          <div class="bo-heading"><h2 id="bo-title">Bot options</h2><div class="bo-drill"></div></div>
          <label class="bo-rank bo-count" hidden>Map bot count <select name="botCount" aria-label="Bot count for this map" aria-describedby="bo-count-info"></select></label>
          <label class="bo-rank">Enemy rank <select name="rank"></select></label>
          <button class="bo-close" type="button" aria-label="Close bot options">×</button>
        </header>
        <main>
          <section class="bo-settings">
            <div class="bo-modes" role="group" aria-label="Bot behavior">
              <button type="button" data-mode="auto">Automatic</button>
              <button type="button" data-mode="custom">Custom</button>
              <button type="button" data-mode="classic">Classic</button>
            </div>
            <p class="bo-description" role="status"></p>
            <div class="bo-classic" hidden><h3>Classic shooting</h3><p></p></div>
            <div class="bo-editor">
              <div class="bo-tabs" role="group" aria-label="Settings category">
                <button type="button" data-tab="shooting">Shooting</button>
                <button type="button" data-tab="movement">Strafing</button>
                <button type="button" data-tab="crouch">Crouching</button>
                <button type="button" class="bo-load"></button>
              </div>
              <div class="bo-fields"></div>
              <p class="bo-tap-info" hidden>These timings control full crouches. Crouch taps are quick dips during a strafe.</p>
            </div>
            <div class="bo-switches">
              <label class="bo-react"><input name="reactive" type="checkbox" role="switch">
                <span><strong>Reactive bots</strong></span></label>
              <label class="bo-react"><input name="crouchTaps" type="checkbox" role="switch">
                <span><strong>Crouch taps</strong></span></label>
              <label class="bo-react bo-first"><input name="shootFirst" type="checkbox" role="switch">
                <span><strong>Shoot before strafe (Harder)</strong></span></label>
            </div>
          </section>
          <section class="bo-chart" aria-label="Compare rank presets">
            <div class="bo-chart-head"><h3>Compare ranks</h3>
              <select name="metric" aria-label="Graph metric"></select>
            </div>
            <p class="bo-hint">Select a bar to change the drill rank.</p>
            <div class="bo-bars"></div>
            <p class="bo-note"></p>
          </section>
        </main>
        <footer><div class="bo-feedback"><div id="bo-count-info" hidden></div><div class="bo-status" role="status"></div></div>
          <button type="button" class="bo-cancel">Cancel</button>
          <button type="submit" class="bo-apply">Save changes</button>
        </footer>
      </form>`;
    const $ = selector => dlg.querySelector(selector);
    const form = $("form"), { rank, metric, reactive, shootFirst, crouchTaps, botCount } = form.elements;
    const slots = state.slots;
    const mapCounts = { ...saved?.mapCounts };
    if (slots) {
      $(".bo-count").hidden = $("#bo-count-info").hidden = false;
      botCount.add(new Option("Default (" + slots.standard + ")", "0"));
      for (let n = slots.min; n <= slots.max; n++) {
        botCount.add(new Option(n + " of " + slots.max, String(n)));
      }
      const preferred = mapCounts[slots.map];
      botCount.value = Number.isSafeInteger(preferred) && preferred >= slots.min ? String(api.countFor(code)) : "0";
      const describe = () => {
        const n = Number(botCount.value) || slots.standard;
        const capped = mapCounts[slots.map] > slots.max;
        const text = n < slots.max ? "Spots shuffle each round." : "All spots active.";
        $("#bo-count-info").textContent = n + " bots on this route. " + text +
          (capped ? " Map preference is " + mapCounts[slots.map] + "." : "");
      };
      botCount.onchange = () => {
        if (botCount.value === "0") delete mapCounts[slots.map];
        else mapCounts[slots.map] = Number(botCount.value);
        describe();
      };
      describe();
    }
    $(".bo-drill").textContent = name || code;
    for (const r of api.choices(state)) rank.add(new Option(r.name, r.id));
    rank.value = state.rank;
    let base = state.rank === "custom" ? "gold" : state.rank;
    const selected = () => api.ranks.find(r => r.id === base);
    const preset = () => selected()?.combat || ranks.find(r => r.id === "gold").combat;
    let mode = state.rank === "custom" ? "custom" : initialMode === "classic" ? "classic" : "auto";
    let tab = "shooting", busy = false, beforeCopy = null;
    reactive.checked = saved?.reactive === true;
    shootFirst.checked = saved?.shootFirst !== false;
    crouchTaps.checked = saved?.crouchTaps !== false;
    const draft = {}, controls = new Map(), bars = new Map();
    for (const [key, title, unit, hint] of fields) {
      const storageKey = key === "crouchChance" ? "strafeChance" : key;
      const [min, max] = api.limits[storageKey];
      metric.add(new Option(title, key));
      if (key === storageKey && Number.isFinite(saved?.[key]) && saved[key] >= min && saved[key] <= max) draft[key] = saved[key];
      const row = document.createElement("div");
      row.className = "bo-field";
      row.innerHTML = `<label for="bo-${key}">${title}</label>
        <input type="range" min="${min}" max="${max}" id="bo-${key}">
        <div class="bo-value"><input type="number" min="${min}" max="${max}" name="${key}" aria-label="${title} in ${unit}"><span>${unit}</span></div>
        <small id="bo-help-${key}">${hint}</small>`;
      if (storageKey === "strafeChance") {
        const split = row.querySelector("small");
        split.className = "bo-split";
        split.title = hint;
      }
      const [slider, number] = row.querySelectorAll("input");
      controls.set(key, { row, slider, number });
      for (const input of [slider, number]) input.setAttribute("aria-describedby", "bo-help-" + key);
      function change(value) {
        if (beforeCopy && valueOf(draft, key) !== value) {
          beforeCopy = null;
          showCopyAction();
          explain();
        }
        draft[storageKey] = key === "crouchChance" ? 100 - value : value;
        slider.value = number.value = value;
        metric.value = key;
        drawGraph();
      }
      slider.oninput = () => change(slider.valueAsNumber);
      number.oninput = () => {
        if (number.value && number.validity.valid) change(number.valueAsNumber);
      };
      number.onchange = () => {
        const value = number.valueAsNumber;
        change(Number.isFinite(value) ? Math.max(min, Math.min(max, Math.round(value))) : valueOf(draft, key));
      };
      row.onfocusin = () => { metric.value = key; drawGraph(); };
      row.querySelector("label").onclick = () => { metric.value = key; drawGraph(); };
      $(".bo-fields").append(row);
    }

    for (const r of [...ranks, api.customBadge]) {
      const custom = r.id === "custom";
      const row = document.createElement("button");
      row.className = custom ? "bo-bar bo-custom" : "bo-bar";
      row.type = "button";
      row.onclick = () => { rank.value = r.id; rank.onchange(); };
      const icon = document.createElement("img");
      icon.src = api.iconFor(r.id);
      icon.alt = "";
      row.innerHTML = '<span></span><div class="bo-track"><i></i></div><b></b>';
      row.firstChild.textContent = r.name;
      row.prepend(icon);
      row.style.setProperty("--rank-color", r.color);
      $(".bo-bars").append(row);
      bars.set(r.id, row);
    }

    function drawGraph() {
      const [key, title, unit, hint] = fields.find(([id]) => id === metric.value);
      const customValue = valueOf({ ...preset(), ...draft }, key);
      const scale = Math.max(unit === "%" ? 100 : 1, ...ranks.map(r => valueOf(r.combat, key)), customValue);
      for (const [id, row] of bars) {
        const value = id === "custom" ? customValue : valueOf(ranks.find(r => r.id === id).combat, key);
        row.querySelector("i").style.width = 100 * value / scale + "%";
        row.querySelector("b").textContent = fmt(value, unit);
        row.setAttribute("aria-pressed", id === rank.value);
      }
      for (const [id, c] of controls) c.row.classList.toggle("is-metric", id === key);
      const chance = mode === "custom" ? draft.strafeChance : preset().strafeChance;
      const strafe = chance + "% strafe", crouch = (100 - chance) + "% crouch";
      for (const id of ["strafeChance", "crouchChance"]) {
        const { row, slider } = controls.get(id);
        const split = id === "strafeChance" ? [strafe, crouch] : [crouch, strafe];
        row.querySelector(".bo-split").textContent = split.join(" / ") + " when both are possible";
        slider.setAttribute("aria-valuetext", split.join(", "));
      }
      const r = selected();
      const note = $(".bo-note");
      if (mode === "classic") note.textContent = "These bars show Automatic presets. Classic uses its own timing.";
      else if (mode === "custom" && r?.combat) {
        const delta = valueOf(draft, key) - valueOf(r.combat, key);
        const amount = Math.abs(delta);
        const diff = unit === "%" ? amount + (amount === 1 ? " percentage point" : " percentage points") : fmt(amount, unit);
        const action = { reactionMs: "Bots are ready to fire", stopMs: "Bots can brake or step", crouchDelayMs: "Bots start crouching" };
        const direction = action[key] ? ["sooner", "later"] :
          key === "crouchHoldMs" || key === "strafeCm" ? ["shorter", "longer"] : ["lower", "higher"];
        const subject = key === "crouchHoldMs" ? "Crouch time" : title;
        note.textContent = !delta ? subject + " matches " + r.name + "." :
          (action[key] || subject + " is") + " " + diff + " " + direction[delta > 0 ? 1 : 0] + " than " + r.name + ".";
      } else note.textContent = hint;
    }

    function showCopyAction() {
      const button = $(".bo-load");
      button.hidden = mode !== "custom" || (!beforeCopy && base === "off");
      button.textContent = beforeCopy ? "Undo copy" : "Copy " + selected().name;
      button.title = beforeCopy ? "Restore your previous slider values" : "Copy all 10 values from the selected rank";
    }

    function explain() {
      const inactive = tab !== "shooting" && mode !== "classic" &&
        (!state.mapBots || !reactive.checked || rank.value === "off" || mirror);
      const line = $(".bo-description");
      line.classList.toggle("bo-warning", inactive);
      line.textContent = inactive ?
        (!state.mapBots ? "These movement settings apply only to map drills." :
          mirror ? "Turn off Mirror to use these movement settings." :
          rank.value === "off" ? "Choose an enemy rank to enable reactions on sight." :
          "Turn on Reactive bots below to use these settings.") :
        mode === "custom" && beforeCopy ? "Copied all 10 settings. Undo before editing to restore your values." :
        mode === "custom" && rank.value === "off" ? "Choose a rank to enable enemy fire. You can still edit your settings." :
        modes[mode];
    }

    function paint() {
      const classic = mode === "classic", custom = mode === "custom", off = rank.value === "off";
      const r = selected();
      for (const b of dlg.querySelectorAll("[data-mode]")) b.setAttribute("aria-pressed", b.dataset.mode === mode);
      for (const b of dlg.querySelectorAll("[data-tab]")) b.setAttribute("aria-pressed", b.dataset.tab === tab);
      explain();
      $(".bo-hint").textContent = custom ? "Select a preset to switch ranks. Custom values are saved separately." : "Select a bar to change the drill rank.";
      $(".bo-classic").hidden = !classic && (!off || custom);
      $(".bo-classic h3").textContent = off ? "Shooting is off" : "Classic shooting";
      $(".bo-classic p").textContent = off ? "Pick a rank to turn on enemy fire." :
        classic ? r.reaction.map(v => Math.round(v * 1000)).join(" – ") + " ms reaction time · " + (r.heads ? "Head aim" : "Body aim") : "";
      $(".bo-editor").hidden = !$(".bo-classic").hidden;
      showCopyAction();
      $(".bo-tap-info").hidden = tab !== "crouch";
      reactive.disabled = crouchTaps.disabled = classic || !state.mapBots;
      shootFirst.disabled = reactive.disabled || !reactive.checked || off || mirror;
      for (const [key, { row, slider, number }] of controls) {
        row.hidden = category(key) !== tab;
        slider.disabled = number.disabled = !custom;
        slider.value = number.value = valueOf(custom ? draft : preset(), key);
      }
      $(".bo-status").textContent = mirror ? "Mirror is on. Bots copy your movements and shots." :
        off ? "Enemy fire is off. Moving bots keep their routes." :
        slots ? "Count per map · Rank per drill · Shared Custom settings" :
        "Rank per drill · Shared Custom settings";
      drawGraph();
    }

    // A fresh custom profile starts from the currently previewed rank.
    function fillMissing() {
      for (const [key, value] of Object.entries(preset())) draft[key] ??= value;
    }
    for (const b of dlg.querySelectorAll("[data-mode]")) b.onclick = () => {
      mode = b.dataset.mode;
      rank.value = mode === "custom" ? "custom" : base;
      if (mode === "custom") fillMissing();
      paint();
    };
    for (const b of dlg.querySelectorAll("[data-tab]")) b.onclick = () => {
      tab = b.dataset.tab;
      if (category(metric.value) !== tab) metric.value = firstMetric[tab];
      paint();
    };
    $(".bo-load").onclick = () => {
      if (beforeCopy) {
        Object.assign(draft, beforeCopy);
        beforeCopy = null;
      } else {
        beforeCopy = { ...draft };
        Object.assign(draft, preset());
      }
      paint();
    };
    reactive.onchange = paint;
    metric.onchange = () => { tab = category(metric.value); paint(); };
    rank.onchange = () => {
      beforeCopy = null;
      if (rank.value === "custom") {
        mode = "custom";
        fillMissing();
      } else {
        base = rank.value;
        if (mode === "custom") mode = "auto";
      }
      paint();
    };
    $(".bo-close").onclick = $(".bo-cancel").onclick = () => { if (!busy) dlg.close(); };
    dlg.oncancel = e => { if (busy) e.preventDefault(); };
    dlg.onclose = () => dlg.remove();
    form.onsubmit = async e => {
      e.preventDefault();
      if (busy) return;
      busy = form.inert = true;
      try {
        if (state.rank !== rank.value) await api.set(code, rank.value);
        if (api.cards.get(code).rank !== rank.value) throw Error("Couldn’t save the rank. Try again.");
        save({ mode: mode === "classic" ? "classic" : "auto", shootFirst: shootFirst.checked, reactive: reactive.checked, crouchTaps: crouchTaps.checked, ...draft, mapCounts });
        dlg.close();
      } catch (error) {
        $(".bo-status").textContent = error.message;
      } finally { busy = form.inert = false; }
    };
    if (mode === "custom") fillMissing();
    paint();
    document.body.append(dlg);
    dlg.showModal();
  }
  window.__aimBotOptions = { open };
})();
