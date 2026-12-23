// Run with the app's Electron binary. Only a temporary session and mock drill data are used.
const { app, BrowserWindow } = require("electron");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const { pathToFileURL } = require("node:url");
const src = path.resolve(__dirname, "../app");
const enemy = require(path.join(src, "enemy-rank"));
const wait = ms => new Promise(resolve => setTimeout(resolve, ms));
const payload = {
  ranks: enemy.RANKS.map(([id,name,p,color]) => ({ id, name, color, reaction:p?.reaction, combat:enemy.COMBAT[id] })),
  limits: enemy.LIMITS,
  cards: { first: { eligible:true, rank:"iron", mapBots:true, slots:{ map:"ascent", min:5, max:10, standard:10 } },
    second: { eligible:true, rank:"gold", mapBots:true, slots:{ map:"ascent", min:5, max:14, standard:14 } },
    elsewhere: { eligible:true, rank:"gold", slots:{ map:"rook", min:5, max:18, standard:15 } },
    third: { eligible:false },
    scripted: { eligible:true, mapBots:true, rank:"gold", slots:null },
    arena: { eligible:true, mapBots:false, rank:"gold" } },
};
const card = (code, name) => `<div class="al-wk-card" data-share-code="${code}">
    <div class="al-wk-art"><img src="/aim-maps/ascent.cover.webp"></div>
    <div class="al-wk-card-map">Ascent</div><div class="al-wk-type">Pre-aim</div>
    <div class="al-wk-body"><h3>${name}</h3></div></div>`;
const html = `<!doctype html><html data-aim-local><body style="margin:0;overflow:hidden;height:100vh"><div class="hall-root">
  <nav class="hall-topnav" style="height:64px;box-sizing:border-box;display:flex;justify-content:end;padding-right:54px;background:#0a0d12;color:white;align-items:center">
  <div class="hall-sens">Sens　　　 0.5</div><div style="width:48px"></div></nav><div class="hall-body"><div class="hall-board is-bleed"><div class="hall-board-body">
  <section class="al-wk"><div class="al-wk-main">${card("first","B Main attack")}${card("second","A Main attack")}${card("third","No bots")}${card("arena","Arena drill")}${card("scripted","Flash route")}</div></section></div></div></div>
  </div></body></html>`;
const tmp = fs.mkdtempSync(path.join(app.getPath("temp"), "openvaim-bot-ui-"));
app.setPath("userData", tmp);
app.whenReady().then(async () => {
  const w = new BrowserWindow({ show:false, width:1220, height:685, useContentSize:true, webPreferences:{backgroundThrottling:false,offscreen:true} });
  const page = w.webContents;
  const run = js => page.executeJavaScript(js);
  const snap = async name => {
    await wait(260);
    if (process.env.BOT_UI_SCREENSHOTS) fs.writeFileSync(path.join(process.env.BOT_UI_SCREENSHOTS, name + ".png"), (await page.capturePage()).toPNG());
  };
  page.on("console-message", ({level, message}) => { if(level === "error") console.log(message); });
  page.session.webRequest.onBeforeRequest({urls:["file:///*"]}, (d,cb) => {
    const icon = d.url.match(/\/studio\/icons\/ranks\/([a-z]+\.(?:png|svg))$/);
    if (icon && !d.url.includes("/app/studio/")) return cb({redirectURL:pathToFileURL(path.join(src,"studio/icons/ranks",icon[1])).href});
    cb({});
  });
  fs.writeFileSync(path.join(tmp,"test.html"), html);
  await w.loadFile(path.join(tmp,"test.html"));
  await run(`
    sessionStorage.setItem('es-ml-launched','1');
    localStorage.setItem('es-ml-picks',JSON.stringify({map:'Ascent'}));
    localStorage.setItem('aim-3d-engine-v1','native');
    window.$ = selector => document.querySelector(selector);
    window.click = selector => $(selector).click();
    window.saved = () => JSON.parse(localStorage.getItem("aim-humanized-v1"));
    window.changeCount = n => {
      const box = $('[name=botCount]');
      box.value = String(n);
      box.dispatchEvent(new Event("change"));
    };
    window.writes = [];
    window.fetch = async url => {
      if(url.includes("/drill-plan")) return {ok:true,json:async()=>({count:14,people:true,spots:14,bots:[],starts:[[0,0,0]],boxes:[],seconds:60})};
      if(!url.includes("/enemy-rank")) return {ok:false,json:async()=>({})};
      if(url.includes("&set=")) { writes.push(url); return {ok:!window.rejectRank, json:async()=>({})}; }
      return {ok:true,json:async()=> (${JSON.stringify(payload)})};
    }; void 0;
  `);
  for (const f of ["theme-esports.css","match-lobby.css","bot-options.css"]) await page.insertCSS(fs.readFileSync(path.join(src,f),"utf8"));
  for (const f of ["bot-options.js","enemy-rank-cards.js","match-lobby.js"]) await run(fs.readFileSync(path.join(src,f),"utf8"));
  for (let i=0; i<50 && !await run("document.querySelector('.es-ml-rank') !== null"); i++) await wait(100);
  await wait(200);
  await run('Array.from(document.querySelectorAll(".es-ml-row")).find(b=>b.textContent.includes("A Main")).click()');
  const checkBadge = async (label, file) => {
    const shown = await run(`(async () => {
      const row = $('.es-ml-rank'), icon = row.querySelector('img');
      if (icon) await icon.decode();
      return [row.querySelector('b').textContent, icon?.src.split('/').pop() ?? null];
    })()`);
    assert.deepEqual(shown,[label,file]);
  };
  await snap("bot-shortcut");
  await checkBadge("Gold","gold.png");
  const pos = await run(`[ $('.hall-sens').getBoundingClientRect().right, $('.es-ml-bot-options').getBoundingClientRect().right,
    $('.es-ml-bot-options').getBoundingClientRect().top - $('.hall-topnav').getBoundingClientRect().bottom ]`);
  console.log("Sensitivity and button right edges, header gap", pos);
  assert(Math.abs(pos[0]-pos[1]) <= 1 && pos[2] >= 8 && pos[2] <= 18);
  await run(`document.dispatchEvent(new KeyboardEvent('keydown',{key:'F8', bubbles:true}))`);
  assert.deepEqual(await run("Array.from($('[name=botCount]').options,x=>Number(x.value))"),[0,5,6,7,8,9,10,11,12,13,14]);
  assert.deepEqual(await run("[$('[name=crouchTaps]').checked,$('[name=crouchTaps]').disabled,$('[name=reactive]').checked]"),[true,false,false]);
  await run("changeCount(5)");
  await snap("bot-options");
  assert.deepEqual(await run(`[$('.bo-drill').textContent, $('select[name=rank]').value,document.querySelectorAll('button.bo-bar').length,$('[name=reactionMs]').valueAsNumber]`),["A Main attack","gold",10,305]);
  const comparisons = await run(`Array.from($('[name=metric]').options, ({value}) => {
    const metric = $('[name=metric]');
    metric.value=value; metric.dispatchEvent(new Event("change"));
    return [value, Array.from(document.querySelectorAll("button.bo-bar:not(.bo-custom) b"), n=>parseInt(n.textContent,10))];
  })`);
  assert.equal(comparisons.length, Object.keys(enemy.LIMITS).length + 1);
  for(const [key, values] of comparisons) assert.deepEqual(values, Object.values(enemy.COMBAT).map(p=>key==="crouchChance" ? 100-p.strafeChance : p[key]));
  await run(`click('[data-tab=shooting]');click('button.bo-bar:nth-child(9)');click('.bo-custom');click('[data-tab=movement]');click('[name=reactive]')`);
  await snap("bot-movement");
  await run("click('[data-tab=crouch]')");
  await run(`const crouchChance = $('[name=crouchChance]');
    crouchChance.value = 40; crouchChance.dispatchEvent(new Event('input'))`);
  assert.equal(await run("$('.bo-bars .bo-custom b').textContent"),"40%");
  assert.equal(await run("$('.bo-description').classList.contains('bo-warning')"),false);
  await snap("bot-crouch");
  await run("click('[data-tab=movement]')");
  assert.equal(await run("$('[name=strafeChance]').valueAsNumber"),60);
  await run("click('[data-tab=crouch]')");
  assert.equal(await run("document.querySelectorAll('.bo-field:not([hidden])').length"),3);
  assert.equal(await run("$('.bo-tap-info').hidden"),false);
  await run("click('[data-tab=shooting]')");
  await snap("bot-shooting");
  assert.equal(await run(`$('[name=strafeCm]').valueAsNumber`),95);
  await run("click('.bo-cancel')");
  await wait(250);
  assert.deepEqual(await run("[saved(), writes.length]"),[null,0]);
  await run("click('.es-ml-bot-options');click('[data-mode=custom]');click('[data-tab=movement]');click('[name=reactive]')");
  assert.equal(await run("document.querySelector('[name=botCount]').value"),"0");
  await run("changeCount(12);click('[name=crouchTaps]')");
  await run("click('[name=reactive]')");
  assert.equal(await run("$('.bo-description').textContent.includes('Turn on Reactive bots')"),true);
  await run("click('[name=reactive]')");
  assert.equal(await run("$('.bo-description').classList.contains('bo-warning')"),false);
  await run(`const speed=$('#bo-stepSpeed'); speed.value=65; speed.dispatchEvent(new Event('input'));
    const chance=$('[name=strafeChance]');chance.value=33;chance.dispatchEvent(new Event('input'))`);
  assert.equal(await run("$('.bo-split').textContent.includes('67% crouch')"),true);
  assert.equal(await run("$('.bo-bars .bo-custom b').textContent"),"33%");
  await run("$('.bo-bars .bo-custom img').decode()");
  assert.equal(await run("$('.bo-bars .bo-custom img').src.endsWith('/ranks/custom.svg')"),true);
  assert.equal(await run("$('.bo-note').textContent.includes('42 percentage points lower than Gold')"),true);
  await run("click('.bo-load')");
  assert.deepEqual(await run("[$('[name=strafeChance]').valueAsNumber,$('.bo-load').textContent]"),[75,"Undo copy"]);
  await run("click('.bo-load')");
  assert.deepEqual(await run("[$('[name=strafeChance]').valueAsNumber,$('[name=stepSpeed]').valueAsNumber]"),[33,65]);
  await run("click('.bo-apply')");
  await wait(80);
  assert.deepEqual(await run("[saved().stepSpeed,saved().strafeChance,saved().reactive,writes.length]"),[65,33,true,1]);
  await checkBadge("Custom","custom.svg");
  if (process.env.BOT_UI_SCREENSHOTS) {
    const rect = await run(`(() => {
      const b = $('.es-ml-rank').getBoundingClientRect();
      return { x:Math.floor(b.x)-10, y:Math.floor(b.y)-8, width:Math.ceil(b.width)+20, height:Math.ceil(b.height)+16 };
    })()`);
    await wait(80);
    fs.writeFileSync(path.join(process.env.BOT_UI_SCREENSHOTS,"bot-custom-rank.png"), (await page.capturePage(rect)).toPNG());
  }
  assert.equal(await run("$('.al-wk-card[data-share-code=second] .es-rank-name').textContent"),"Custom");
  assert.equal(await run("$('.al-wk-card[data-share-code=arena] .es-rank-name').textContent"),"Gold");
  assert.equal(await run("$('.es-ml-facts').textContent.includes('12 bots')"),true);
  assert.equal(await run("__aimEnemyRank.countFor('first')"),10);
  assert.equal(await run("saved().mapCounts.ascent"),12);
  assert.equal(await run("'crouchChance' in saved()"),false);
  await run("click('.es-ml-bot-options');click('[data-mode=classic]')");
  assert.equal(await run("$('[name=reactive]').disabled"),true);
  assert.deepEqual(await run("[saved().crouchTaps,$('[name=crouchTaps]').checked,$('[name=crouchTaps]').disabled]"), [false,false,true]);
  await run("click('[data-mode=auto]');click('[name=crouchTaps]');click('button.bo-bar:nth-child(6)');click('.bo-apply')");
  await wait(100);
  await checkBadge("Diamond","diamond.png");
  assert.deepEqual(await run("[saved().mode,saved().stepSpeed,writes.length,writes[1]]"),["auto",65,2,"/api/local/enemy-rank?code=second&set=diamond"]);
  await run("click('.es-ml-bot-options');click('[data-mode=custom]');click('.bo-load')");
  assert.deepEqual(await run("[saved().crouchTaps,$('[name=crouchTaps]').checked]"),[true,true]);
  assert.equal(await run("$('[name=reactionMs]').valueAsNumber"),220);
  for(const [width,height] of [[1220,685],[1024,640],[1920,1080],[800,600]]) {
    w.setContentSize(width,height);
    await wait(120);
    for(const tab of ["shooting","crouch","movement"]) {
      await run("click('[data-tab="+tab+"]')");
      assert.equal(await run("Array.from(document.querySelectorAll('.bo-field:not([hidden]) small')).every(el=>el.getClientRects().length>0)"),true);
      const fits = await run("$('#aim-combat main').scrollHeight <= $('#aim-combat main').clientHeight + 1");
      assert(fits, tab + " does not fit " + width + "x" + height);
    }
    if (width===1920) await snap('bot-large');
    const overflow = await run(`(()=>{const m=$('#aim-combat main');return [m.scrollWidth-m.clientWidth,m.scrollHeight-m.clientHeight,$('.bo-apply').getBoundingClientRect().bottom<=innerHeight]})()`);
    console.log(width,height,"overflow x/y, save visible",overflow);
    assert(overflow[0] <= 1 && overflow[2]);
    if(width>=1220)assert(overflow[1] <= 1);
  }
  await run("click('.bo-close')");
  await wait(120);
  await checkBadge("Diamond","diamond.png");
  await run(`click('.es-ml-bot-options');window.rejectRank=true;click('button.bo-bar:nth-child(1)');click('.bo-apply')`);
  await wait(100);
  assert.deepEqual(await run("[!!$('#aim-combat').open,__aimEnemyRank.cards.get('second').rank,saved().mode]"),[true,"diamond","auto"]);
  await run(`window.rejectRank=false;click('.bo-close')`);
  await wait(80);
  await run(`Array.from(document.querySelectorAll(".es-ml-row")).find(b=>b.textContent.includes("B Main")).click();click('.es-ml-bot-options')`);
  assert.equal(await run("$('[name=botCount]').value"),"10");
  await run("click('.bo-apply')");
  assert.equal(await run("saved().mapCounts.ascent"),12);
  await run("click('.es-ml-bot-options');changeCount(0);click('.bo-apply')");
  assert.equal(await run("__aimEnemyRank.countFor('second')"),14);
  await run('Array.from(document.querySelectorAll(".es-ml-row")).find(b=>b.textContent.includes("No bots")).click()');
  assert.equal(await run("$('.es-ml-bot-options').hidden"),true);
  await run('Array.from(document.querySelectorAll(".es-ml-row")).find(b=>b.textContent.includes("Arena drill")).click()');
  assert.equal(await run("$('.es-ml-bot-options').hidden"),true);
  await run("__aimEnemyRank.openOptions('arena','Arena drill')");
  assert.equal(await run("!!document.querySelector('#aim-combat[open]')"),false);
  await run('Array.from(document.querySelectorAll(".es-ml-row")).find(b=>b.textContent.includes("Flash route")).click()');
  assert.equal(await run("$('.es-ml-bot-options').hidden"),false);
  await run("click('.es-ml-bot-options')");
  assert.deepEqual(await run("[$('#aim-combat').open,$('.bo-count').hidden,$('[name=reactive]').disabled,$('[name=crouchTaps]').disabled]"),[true,true,false,false]);
  await run("click('button.bo-bar:nth-child(9)');click('.bo-apply')");
  await wait(100);
  await checkBadge("Radiant","radiant.png");
  await run("click('.es-ml-rank button:last-child')");
  await wait(100);
  await checkBadge("Custom","custom.svg");
  assert.equal(await run("__aimEnemyRank.cards.get('scripted').rank"),"custom");
  assert.equal(await run("$('.es-ml-rank button:last-child').disabled"),true);
  await run("click('.es-ml-rank button:first-child')");
  await wait(100);
  await checkBadge("Radiant","radiant.png");
  await run("click('.es-ml-bot-options')");
  assert.equal(await run("$('[name=rank]').lastElementChild.value"),"custom");
  await run("$('[name=rank]').value='custom';$('[name=rank]').onchange()");
  assert.equal(await run("$('[name=stepSpeed]').valueAsNumber"),65);
  assert.equal(await run("$('[name=shootFirst]').checked"),true);
  await run("click('[name=shootFirst]');click('.bo-apply')");
  await wait(100);
  assert.equal(await run("saved().shootFirst"),false);
  await checkBadge("Custom","custom.svg");
  const pick = async name => {
    await run(`Array.from(document.querySelectorAll(".es-ml-row")).find(b=>b.textContent.includes('${name}')).click()`);
    await wait(80);
  };
  await pick("Arena drill");
  await checkBadge("Gold","gold.png");
  await pick("B Main");
  await checkBadge("Iron","iron.png");
  await run("click('.es-ml-rank button:first-child')");
  await wait(100);
  await checkBadge("Off",null);
  await run("click('.es-ml-rank button:last-child')");
  await wait(100);
  await checkBadge("Iron","iron.png");
  await pick("Flash route");
  await checkBadge("Custom","custom.svg");
  await run("click('.es-ml-bot-options'); click('button.bo-bar:nth-child(9)');click('.bo-apply')");
  await wait(100);
  await checkBadge("Radiant","radiant.png");
  await run("click('.es-ml-bot-options');click('[data-mode=custom]');click('.bo-apply')");
  await wait(100);
  await checkBadge("Custom","custom.svg");
  await run("click('.es-ml-bot-options');click('button.bo-bar:nth-child(9)');click('[data-mode=classic]');click('.bo-apply')");
  await wait(100);
  await checkBadge("Radiant","radiant.png");
  console.log("Bot options UI and custom rank badges passed");
  app.exit(0);
}).catch(err => { console.error(err); app.exit(1); });
