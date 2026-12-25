// ui-scale-v1: how much bigger than its 1920x1080 layout the UI is shown in a window of this size.
"use strict";
const uiScale = (width, height) => Math.round(Math.max(1, Math.min(2, width / 1920, height / 1080)) * 100) / 100;
module.exports = { uiScale };
