import assert from 'node:assert/strict';
import {readFileSync,existsSync,readdirSync} from 'node:fs';
import path from 'node:path';
import {docsRoot,root} from './inventory.mjs';
import {referenceModel,libraries,slug} from './reference-model.mjs';
import {signatureParts,argumentDescription} from './fields.mjs';
import {navigationPages} from './navigation.mjs';

const read=relative=>readFileSync(path.join(docsRoot,relative),'utf8').replaceAll('\r\n','\n');
const {entries,records,hashes}=referenceModel();
const manifest=JSON.parse(read('api-manifest.json'));
assert.deepEqual(manifest.sourceHashes,hashes,'Native source changed: review the contracts, then regenerate.');
const key=r=>`${r.file}:${r.target}:${r.name}`;
assert.deepEqual(manifest.exports.map(key).sort(),records.map(key).sort(),'Native export coverage is stale.');
assert.equal(new Set(records.map(r=>r.name)).size,records.length,'Duplicate native callable names.');
assert.equal(new Set(entries.map(e=>e.page)).size,entries.length,'Duplicate function page routes.');
assert.equal(manifest.functions.length,entries.length,'Function-page manifest is stale.');
for(const entry of entries) {
  const text=read(entry.page+'.mdx');
  assert(text.includes(`title: ${JSON.stringify(entry.name)}`),`Incorrect function title: ${entry.name}`);
  assert(text.includes(entry.signature)&&text.includes(entry.example),`Stale signature/example: ${entry.name}`);
  for(const heading of ['Aliases','Arguments','Returns','Example'])assert(text.includes(`## ${heading}`),`Missing ${heading}: ${entry.name}`);
  for(const alias of entry.aliases)assert(text.includes('`'+alias+'`'),`Undocumented alias: ${alias}`);
  const args=signatureParts(entry.signature).arguments;
  assert.equal([...text.matchAll(/<ParamField /g)].length,args.length,`Incorrect argument fields: ${entry.name}`);
  for(const arg of args)assert(text.includes(argumentDescription(entry,arg)),`Missing argument description: ${entry.name}.${arg.name}`);
  assert(!text.includes('Source-reviewed reference')&&!text.includes('**Source:**'),`Implementation boilerplate in ${entry.name}`);
}
const config=JSON.parse(read('docs.json'));
assert.equal(config.appearance.default,'dark');
assert.equal(config.appearance.strict,true);
assert.equal(config.interaction.drilldown,false,'Expanding a category must not navigate.');
assert(!config.navigation.tabs,'The site must be a single reference sidebar.');
assert.equal(config.navigation.groups[0].group,'API Reference');
const groups=config.navigation.groups[0].pages.filter(p=>typeof p==='object');
assert.equal(groups.length,libraries.length);
for(const group of groups){
  assert(!group.root&&group.icon&&group.expanded===false,`Category must use an independent title link and disclosure: ${group.group}`);
  assert(group.pages[0].endsWith('/index'),`Missing category overview: ${group.group}`);
}
const navigation=navigationPages(config.navigation);
for(const page of navigation)assert(existsSync(path.join(docsRoot,page+'.mdx')),`Missing page: ${page}`);
assert(navigation.every(page=>page==='introduction'||page.startsWith('reference/')),'Guide or recipe in navigation.');
for(const asset of [config.logo.dark,config.logo.light,config.favicon])assert(existsSync(path.join(docsRoot,asset.slice(1))),`Missing asset: ${asset}`);
function walk(dir) {
  return readdirSync(dir,{withFileTypes:true}).flatMap(e=>['node_modules','.mintlify','.git'].includes(e.name)?[]:e.isDirectory()?walk(path.join(dir,e.name)):[path.join(dir,e.name)]);
}
const mdx=walk(docsRoot).filter(f=>f.endsWith('.mdx'));
assert.equal(mdx.length,navigation.length,'Unlinked or stale MDX pages remain.');
const headings=new Map();
for(const file of mdx) {
  const text=readFileSync(file,'utf8').replaceAll('\r\n','\n');
  assert(/^---\n[\s\S]*?^title:/m.test(text),`Missing frontmatter: ${file}`);
  const clean=text.replace(/^(?:```|~~~)[\s\S]*?^(?:```|~~~)\s*$/gm,'');
  const seen=new Map();
  headings.set(file,new Set([...clean.matchAll(/^#{1,6}\s+(.+)$/gm)].map(m=>{
    const base=slug(m[1]);const count=seen.get(base)||0;seen.set(base,count+1);return count?`${base}-${count+1}`:base;
  })));
}
let links=0;
for(const file of mdx) {
  const text=readFileSync(file,'utf8').replaceAll('\r\n','\n').replace(/^(?:```|~~~)[\s\S]*?^(?:```|~~~)\s*$/gm,'');
  for(const match of text.matchAll(/\]\(([^)]+)\)|href="([^"]+)"/g)) {
    const url=match[1]||match[2];
    if(!url.startsWith('/')&&!url.startsWith('#'))continue;
    const [page,anchor]=url.split('#');
    const target=page?path.join(docsRoot,page.replace(/^\//,'')+'.mdx'):file;
    assert(existsSync(target),`Broken reference link ${url} in ${file}`);
    if(anchor)assert(headings.get(target)?.has(anchor),`Broken anchor ${url} in ${file}`);
    links++;
  }
}
const signalSource=readFileSync(path.join(root,'Roblox/Environment/Libraries/Signal.hpp'),'utf8');
const customSource=signalSource.match(/R"SIGNAL\(([\s\S]*?)\)SIGNAL"/)[1];
const signalNames=entries.filter(e=>e.library==='signals').flatMap(e=>[e.name,...e.aliases]).join('\n');
for(const match of customSource.matchAll(/(?:function|\n)\s*(Signal|Connection)[:.](\w+)/g))
  if(!match[2].startsWith('__'))assert(signalNames.includes(match[2]),`Undocumented custom Signal method: ${match[2]}`);
const bootstrap=readFileSync(path.join(root,'Roblox/Environment/Environment.cpp'),'utf8');
const compat=read('reference/runtime/compatibility.mdx');
for(const match of bootstrap.matchAll(/G\.(\w+)\s*=\s*G\.\1\s+or/g))assert(compat.includes(match[1]),`Undocumented bootstrap alias: ${match[1]}`);
console.log(`PASS: ${entries.length} function pages, ${records.length} native callable names, ${libraries.length} expandable libraries, ${mdx.length} total pages, ${links} reference links, typed argument descriptions, source hashes, assets, and no guide/recipe pages.`);
