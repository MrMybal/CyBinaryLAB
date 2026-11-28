import { copyFileSync, readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';

const command = process.argv[2] ?? 'build';
if (!['build', 'check'].includes(command) || process.argv.length > 3) {
  throw new Error('Usage: node .CyDocBuild/build.mjs [build|check]');
}
if (Number(process.versions.node.split('.')[0]) < 22) throw new Error('Node.js 22+ is required.');
if (!process.env.CYDOC_CHECKOUT) throw new Error('Set CYDOC_CHECKOUT to a built CyDoc 0.2.0 checkout (9837f81). See .CyDocBuild/README.md.');
const checkout = resolve(process.env.CYDOC_CHECKOUT);
const pkg = JSON.parse(readFileSync(resolve(checkout, 'package.json'), 'utf8'));
if (pkg.name !== 'cydoc' || pkg.version !== '0.2.0') {
  throw new Error(`Expected CyDoc 0.2.0 (9837f81); found ${pkg.name} ${pkg.version}.`);
}
const config = fileURLToPath(new URL('cydoc.config.json', import.meta.url));
const result = spawnSync(process.execPath, [resolve(checkout, 'tools/cli.mjs'), command, config], { stdio: 'inherit' });
if (result.error) throw result.error;
process.exitCode = result.status ?? 1;
if (process.exitCode === 0) {
  // Application-owned entry template; all content and runtime bundles remain CyDoc outputs.
  const settings = JSON.parse(readFileSync(config, 'utf8'));
  const workspace = fileURLToPath(new URL('./', import.meta.url));
  copyFileSync(resolve(workspace, 'reader.html'), resolve(workspace, settings.out, 'Documentation.html'));
}
