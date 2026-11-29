import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import path from 'node:path';
import {docsRoot} from './inventory.mjs';
import {navigationPages} from './navigation.mjs';

const base=process.argv[2]||'http://localhost:3000';
const manifest=JSON.parse(readFileSync(path.join(docsRoot,'api-manifest.json'),'utf8'));
const config=JSON.parse(readFileSync(path.join(docsRoot,'docs.json'),'utf8'));
const pages=navigationPages(config.navigation);
let checked=0;
// Limit concurrency to avoid overwhelming the local Mintlify dev compiler.
for(let i=0;i<pages.length;i+=4) {
  const results=await Promise.allSettled(pages.slice(i,i+4).map(async page=>{
    const response=await fetch(`${base}/${page}`,{signal:AbortSignal.timeout(30000)});
    assert.equal(response.status,200,`Route ${page}`);
    const html=await response.text();
    assert(html.includes('id="content-area"'),`Missing rendered content: ${page}`);
    assert(html.includes('__byteReferenceUI'),`Custom navigation script was not included: ${page}`);
    const ids=new Set([...html.matchAll(/\bid="([^"]+)"/g)].map(m=>m[1]));
    for(const entry of manifest.exports.filter(r=>r.page===page)) {
      for(const section of ['aliases','arguments','returns','example'])
        assert(ids.has(section),`Missing ${section} section: ${entry.name} -> ${page}`);
      checked++;
    }
  }));
  for(const result of results) if(result.status==='rejected') throw result.reason;
}
for(const asset of [config.logo.dark,config.favicon,'/style.css','/ui.js']) {
  const response=await fetch(base+asset,{signal:AbortSignal.timeout(10000)});
  assert.equal(response.status,200,`Asset ${asset}`);
}
const categoryRoutes=config.navigation.groups[0].pages.filter(page=>typeof page==='object')
  .map(group=>group.pages[0].replace(/\/index$/,''));
for(const route of categoryRoutes){
  const response=await fetch(`${base}/${route}`,{signal:AbortSignal.timeout(10000)});
  assert.equal(response.status,200,`Category title link ${route}`);
  assert((await response.text()).includes('id="available-functions"'),`Category title must open its directory: ${route}`);
}
console.log(`PASS: ${pages.length} rendered routes, dedicated Aliases/Arguments/Returns/Example sections for ${checked} native callable names, logo/favicon/CSS served. This checks server-rendered HTML, not browser layout or interactive search.`);
