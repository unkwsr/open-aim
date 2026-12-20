import { createPrivateKey } from 'node:crypto';
import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { publicHex } from './keygen.mjs';
import { open, seal } from './signatures.mjs';
import { classify } from '../upstream/rules.mjs';

const [site] = process.argv.slice(2);
const key = createPrivateKey(readFileSync('build/tmp/aimval-release-test.pem'));
const path = join(site, 'dev/manifest.json');
const manifest = open(readFileSync(path), publicHex(key));
manifest.content.files = manifest.content.files.filter(file => classify(file.path).action === 'import');
writeFileSync(path, seal(manifest, key));
