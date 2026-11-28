import assert from 'node:assert/strict';
import { readFileSync, existsSync } from 'node:fs';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { execFileSync } from 'node:child_process';
import { runInNewContext } from 'node:vm';

const root = fileURLToPath(new URL('../', import.meta.url));
const read = path => readFileSync(resolve(root, path), 'utf8');
const manifest = JSON.parse(read('Documentation/DocData/manifest.json'));
const report = JSON.parse(read('Documentation/DocData/translation-report.json'));
const config = JSON.parse(read('.CyDocBuild/cydoc.config.json'));
assert.equal(manifest.defaultLocale, 'en');
assert.deepEqual(manifest.locales.map(locale => locale.code), ['en', 'fr']);
for (const field of ['missing', 'outdated', 'untracked']) assert.deepEqual(report[field], []);
const pages = new Map(manifest.pages.map(page => [`${page.locale}/${page.id}`, page]));
assert.equal(pages.size, manifest.pages.length, 'Duplicate page/locale');
const anchors = page => [...new Set([...page.headings.map(heading => heading.id), ...(page.anchors ?? [])])].sort();
const validateRoute = (locale, route) => {
  const [id, anchor] = route.split('#');
  const page = pages.get(`${locale}/${id}`);
  assert.ok(page, `Missing destination ${locale}/${route}`);
  if (anchor) assert.ok(anchors(page).includes(anchor), `Missing anchor ${locale}/${route}`);
};
const metadata = source => Object.fromEntries(source.split('---')[1].trim().split(/\r?\n/).map(line => {
  const colon = line.indexOf(':');
  return [line.slice(0, colon), line.slice(colon + 1).trim()];
}));
const richBlocks = source => [...source.matchAll(/```(diagram|graph|steps)\r?\n([\s\S]*?)\r?\n```/g)].map(match => {
  const block = JSON.parse(match[2]);
  return { kind: match[1], id: block.id, type: block.type,
    nodes: block.nodes?.map(node => ({ id: node.id, link: node.link, inputs: node.inputs?.map(port => port.id), outputs: node.outputs?.map(port => port.id) })),
    actors: block.actors?.map(actor => actor.id), edges: block.edges, links: block.links,
    messages: block.messages?.map(({ from, to, reply }) => ({ from, to, reply })),
    steps: block.items?.map(item => ['title', 'body', 'result', 'troubleshooting'].filter(key => item[key]?.trim())) };
});
for (const page of manifest.pages.filter(page => page.locale === 'en')) {
  const french = pages.get(`fr/${page.id}`);
  assert.ok(french, `Missing French page ${page.id}`);
  assert.notEqual(french.text, page.text, `Untranslated page ${page.id}`);
  assert.deepEqual(anchors(french), anchors(page), `Anchor parity ${page.id}`);
  assert.ok(page.text.trim() && french.text.trim());
  const englishSource = read(`.CyDocBuild/manual/en/${page.id}.md`);
  const frenchSource = read(`.CyDocBuild/manual/fr/${page.id}.md`);
  const en = metadata(englishSource), fr = metadata(frenchSource);
  assert.equal(fr.sourceRevision, en.revision, `Outdated translation ${page.id}`);
  for (const key of ['parent', 'previous', 'next', 'order']) assert.equal(fr[key], en[key], `${key} parity ${page.id}`);
  assert.deepEqual(richBlocks(frenchSource), richBlocks(englishSource), `Rich block identities ${page.id}`);
}
assert.equal(manifest.pages.filter(page => page.locale === 'en').length, manifest.pages.filter(page => page.locale === 'fr').length);
for (const page of manifest.pages) {
  assert.ok(!/DocAI|audience:\s*(ai|internal)|CYDOC_CHECKOUT/.test(page.text), `Internal content in ${page.id}`);
  for (const direction of ['previous', 'next']) if (page[direction]) validateRoute(page.locale, page[direction]);
  const seen = new Set([page.id]);
  for (let parent = page.parent; parent;) {
    assert.ok(!seen.has(parent), `Parent cycle ${page.id}`);
    seen.add(parent);
    const target = pages.get(`${page.locale}/${parent}`);
    assert.ok(target, `Missing parent ${parent}`);
    parent = target.parent;
  }
}

// Compare with the committed export when Git is available; standalone exports still work.
let old;
try {
  old = JSON.parse(execFileSync('git', ['-c', `safe.directory=${root.replaceAll('\\', '/').replace(/\/$/, '')}`, '-C', root, 'show', 'HEAD:Documentation/DocData/manifest.json'], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'], maxBuffer: 8 * 1024 * 1024 }));
} catch { console.log('Committed-route comparison unavailable (no Git baseline).'); }
if (old) for (const page of old.pages) {
  validateRoute(page.locale, page.id);
  for (const anchor of anchors(page)) validateRoute(page.locale, `${page.id}#${anchor}`);
}

const bootstrap = {};
runInNewContext(read('Documentation/DocData/data.js'), bootstrap);
assert.equal(JSON.stringify(bootstrap.CYDOC_DATA), JSON.stringify(manifest), 'Bootstrap/manifest mismatch');
assert.deepEqual(Array.from(bootstrap.CYDOC_OPTIONS.modules), config.modules);
assert.deepEqual(config.modules, ['graph']);
const html = read('Documentation/Documentation.html');
assert.equal(html, read('.CyDocBuild/reader.html'), 'Reader entry differs from its source template');
assert.ok(!/type=["']module/.test(html), 'Offline bootstrap must use classic scripts');
for (const match of html.matchAll(/(?:src|href)="([^"]+)"/g)) {
  assert.ok(match[1].startsWith('DocData/'), `Nonlocal entry resource ${match[1]}`);
  assert.ok(existsSync(resolve(root, 'Documentation', match[1])), `Missing runtime resource ${match[1]}`);
}
for (const module of ['image', 'video', 'gif', 'gallery', 'mesh', 'graph']) {
  assert.equal(existsSync(resolve(root, `Documentation/DocData/media-${module}.js`)), config.modules.includes(module));
}
assert.ok(existsSync(resolve(root, 'Documentation/DocAI.md')));
assert.ok(existsSync(resolve(root, 'Documentation/DocData/assets/CyDoc-LICENSE.txt')));
for (const path of ['README.md', 'README.fr.md', 'app/README.md', 'ui/README.md']) {
  for (const match of read(path).matchAll(/(?:\.\.\/)?Documentation\/Documentation\.html#\/([^/\s)"<]+)\/([^/\s)"<]+)(?:\/([^\s)"<]+))?/g)) {
    const locale = decodeURIComponent(match[1]);
    validateRoute(locale, `${decodeURIComponent(match[2])}${match[3] ? `#${decodeURIComponent(match[3])}` : ''}`);
  }
}
for (const locale of ['en', 'fr']) validateRoute(locale, 'overview');
const application = read('app/src/main.cpp');
assert.ok(application.includes('#/en/overview') && application.includes('#/fr/overview'), 'Native help routes changed');
assert.ok(application.includes('Documentation.html'));
const cmake = read('app/CMakeLists.txt');
assert.ok(cmake.includes('copy_directory "${PROJECT_SOURCE_DIR}/Documentation"'));
assert.ok(cmake.includes('DESTINATION "${CMAKE_INSTALL_BINDIR}/Documentation"'));
const sample = readFileSync(resolve(root, 'tests/corpus/formats/extension_changee.txt'));
assert.equal(sample.subarray(0, 5).toString('ascii'), '%PDF-', 'Tutorial sample changed');
console.log(`Verified ${manifest.pages.length / 2} pages per language, translations, stable routes${old ? ' against Git HEAD' : ''}, learning paths, media identities, offline resources and help links.`);
