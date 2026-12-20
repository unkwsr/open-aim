'use strict';

const assert = require('node:assert/strict');
const { materialMaps } = require('./jade-materials.cjs');

const base = { width: 2, height: 1, rgba: Buffer.from([255, 128, 0, 37, 255, 255, 255, 255]) };
const mrao = { width: 1, height: 1, rgba: Buffer.from([12, 34, 128, 255]) };
const maps = materialMaps(base, mrao);
assert.deepEqual([...maps.color.rgba], [188, 93, 0, 37, 188, 188, 188, 255]);
assert.deepEqual([...maps.orm.rgba], [255, 34, 12, 255, 255, 34, 12, 255]);
assert.deepEqual([...base.rgba], [255, 128, 0, 37, 255, 255, 255, 255]);
assert.throws(() => materialMaps(base, { width: 0, height: 1, rgba: Buffer.alloc(0) }));
