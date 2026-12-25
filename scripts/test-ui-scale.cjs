const test = require("node:test"), assert = require("node:assert");
const { uiScale } = require("../app/ui-scale.js");
test("the UI grows with the window and never shrinks below 100%", () => {
  assert.equal(uiScale(1920, 1080), 1);
  assert.equal(uiScale(2560, 1440), 1.33);
  assert.equal(uiScale(3440, 1440), 1.33); // ultrawide: by height
  assert.equal(uiScale(1920, 1440), 1); // 4:3: by width
  assert.equal(uiScale(1366, 768), 1);
  assert.equal(uiScale(7680, 4320), 2);
});
