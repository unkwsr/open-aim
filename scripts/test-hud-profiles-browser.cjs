// Uses the local Playwright installation via NODE_PATH. No lobby server needed.
let chromium;
try { ({ chromium } = require("playwright")); }
catch (error) { if (error.code !== "MODULE_NOT_FOUND") throw error; }
const assert = require("node:assert/strict");
const test = require("node:test");

test("HUD editor, focus, layout, persistence and confirmation", async t => {
  if (!chromium) return t.skip("Set NODE_PATH to the local Playwright installation.");
  const browser = await chromium.launch();
  t.after(() => browser.close());
  const context = await browser.newContext();
  const page = await context.newPage();
  page.setDefaultTimeout(2500);
  const errors = [];
  page.on("pageerror", e => errors.push(e.message));
  await page.route("https://hud.test/**", route => route.fulfill({
    contentType: "text/html",
    body: '<html data-aim-local><body style="background:#10141a"><div class="aim-video-panel"><div data-setting="showPerformance"></div></div></body></html>'
  }));
  async function load() {
    await page.goto("https://hud.test/");
    for (const file of ["theme-esports.css", "movement-hud.css"]) {
      await page.addStyleTag({ path: require.resolve("../app/" + file) });
    }
    await page.evaluate(() => { window.__aimWatchPage = () => {}; });
    for (const file of ["video-settings.js", "shooting-error.js", "movement-hud.js"]) {
      await page.addScriptTag({ path: require.resolve("../app/" + file) });
    }
    assert.equal(await page.locator(".es-shotgraph-setting + .es-movehud-setting").count(), 1);
  }
  await load();
  const panel = page.locator(".es-movehud-setting");
  const field = key => panel.locator('[name="' + key + '"]');
  const click = name => panel.getByRole("button", { name, exact: true }).click();
  const read = () => page.evaluate(() => window.__aimTrainingSettings());
  const rows = panel.locator("tbody tr");
  assert.ok(await panel.getByText("No jump sessions yet.").isVisible());
  await page.evaluate(() => {
    const sessions = Array.from({ length: 12 }, (_, i) => ({
      date: new Date(Date.UTC(2026, 9, 1 + i)).toISOString(), attempts: 10 + i,
      success: 5, perfect: 2, best: 4, meanMs: -2.37, sdMs: 8.82, tolerance: 3
    }));
    sessions.push(null, { ...sessions[0], date: "bad" }, { ...sessions[11], attempts: 0 });
    localStorage.setItem("aim-training-history-v1", JSON.stringify(sessions));
  });
  await rows.first().waitFor();
  assert.equal(await rows.count(), 10);
  assert.equal(await rows.first().locator("td").first().evaluate(cell => getComputedStyle(cell).color), "rgb(231, 233, 238)");
  assert.deepEqual((await rows.first().locator("td").allTextContents()).slice(-7),
    ["21", "5", "2", "4", "-2.4", "8.8", "0 to +3"]);
  assert.equal(await rows.last().locator("td").nth(1).textContent(), "12");
  assert.match(await panel.locator(".mh-preview").textContent(), /Keys/);
  assert.doesNotMatch(await panel.textContent(), /±/);
  await field("enabled").focus();
  await page.keyboard.press("Tab");
  assert.equal(await page.evaluate(() => document.activeElement.name), "auto");
  await page.keyboard.press("Shift+Tab");
  assert.equal(await page.evaluate(() => document.activeElement.name), "enabled");
  await field("locked").check();
  assert.ok(await field("auto").isDisabled());
  await field("locked").uncheck();
  await field("dedicated").selectOption("true");
  for (const ticks of [6, 3, 2, 1]) {
    await field("tolerance").selectOption(String(ticks));
    assert.equal((await read()).tolerance, ticks);
  }
  await field("tolerance").selectOption("custom");
  await field("ticks").fill("0");
  await field("ticks").press("Tab");
  for (const id of ["minimal", "aim", "movement", "full"]) {
    await field("active").selectOption(id);
    const snapshot = await read();
    assert.equal(snapshot.active, id);
    const expected = snapshot.profiles.find(p => p.id === id).blocks;
    assert.deepEqual(await panel.locator("[data-block]:checked").evaluateAll(nodes => nodes.map(n => n.dataset.block)), expected);
    assert.equal((await panel.locator(".mh-preview").textContent()).split("\n").length, expected.length);
  }
  await click("Duplicate");
  await field("title").fill("Full");
  await field("title").press("Enter");
  assert.ok(await panel.getByRole("alert").isVisible());
  await field("title").fill("Custom");
  await field("title").press("Enter");
  await panel.locator("[data-block=mouse]").uncheck();
  await field("position").selectOption("top-right");
  await field("scale").press("End");
  await field("opacity").press("ArrowLeft");
  await click("Rename");
  await field("title").fill("My profile");
  await click("Confirm");
  await load();
  const state = await read();
  assert.equal(state.tolerance, 0);
  assert.equal(state.dedicated, true);
  assert.equal(state.auto, false);
  assert.equal(state.profiles[4].name, "My profile");
  assert.equal(state.profiles[4].position, "top-right");
  assert.equal(state.profiles[4].scale, 1.5);
  assert.equal(state.profiles[4].opacity, .95);
  assert.equal(state.profiles[4].blocks.length, 8);
  assert.equal(state.profiles[3].blocks.length, 9);
  await field("active").selectOption("minimal");
  await field("auto").selectOption("true");
  await field("active").selectOption(state.active);
  assert.equal((await read()).auto, false);
  assert.equal(await field("auto").inputValue(), "false");
  for (const width of [900, 600, 360]) {
    await page.setViewportSize({ width, height: 900 });
    assert.ok(await panel.evaluate(el => el.scrollWidth <= el.clientWidth), "Overflow at " + width);
    if (process.env.HUD_SCREENSHOTS) await panel.screenshot({path: process.env.HUD_SCREENSHOTS + width + ".png"});
  }
  const history = panel.locator(".mh-history");
  await history.focus();
  await page.keyboard.press("ArrowRight");
  await page.waitForFunction(() => document.querySelector(".mh-history").scrollLeft > 0);
  await click("Delete");
  await page.keyboard.press("Escape");
  assert.equal((await read()).profiles.length, 5);
  await click("Delete");
  await click("Confirm");
  assert.equal((await read()).profiles.length, 4);
  assert.ok(await panel.locator("[data-edit=Delete]").isDisabled());
  await panel.locator("[data-block=fps]").uncheck();
  await click("Reset");
  await click("Confirm");
  assert.equal((await read()).profiles[3].blocks.length, 9);
  await click("New");
  await field("title").fill("Blank");
  await click("Confirm");
  assert.deepEqual((await read()).profiles[4].blocks, []);
  await page.locator(".es-colorgrade-setting [data-value=warm]").click();
  assert.equal(await page.locator("html").getAttribute("data-es-color-grade"), "warm");
  assert.deepEqual(errors, []);
});
