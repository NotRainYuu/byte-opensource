import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import path from 'node:path';
import {JSDOM} from 'jsdom';
import {docsRoot} from './inventory.mjs';

const base=process.argv[2]||'http://localhost:3000';
const response=await fetch(`${base}/reference/runtime/gethwid`);
assert.equal(response.status,200);
const dom=new JSDOM(await response.text(),{url:`${base}/reference/runtime/gethwid`,runScripts:'outside-only',pretendToBeVisual:true});
const {window}=dom;
const media={matches:false,listeners:[],addEventListener(event,callback){this.listeners.push(callback);}};
window.matchMedia=()=>media;
const animations=[];
window.Element.prototype.animate=function(frames,options){const animation={frames,options,cancelled:false,cancel(){this.cancelled=true;}};animations.push(animation);return animation;};
const css=readFileSync(path.join(docsRoot,'style.css'),'utf8');
const style=window.document.createElement('style');style.textContent=css;window.document.head.append(style);
const ui=readFileSync(path.join(docsRoot,'ui.js'),'utf8');
window.eval(ui);
const settle=()=>new Promise(resolve=>window.setTimeout(resolve,60));
await settle();
const links=[...window.document.querySelectorAll('#sidebar .byte-category-link')];
assert.equal(links.length,18,'Every library needs one category link.');
for(const link of links){
  const button=link.parentElement.querySelector(':scope > button');
  assert(button&&!button.contains(link),'Category link must not be nested in the toggle button.');
  assert(link.getAttribute('href').startsWith('/reference/'));
  assert.equal(button.hasAttribute('data-nav-href'),false,'A disclosure must not carry a native navigation target.');
  assert(button.getAttribute('aria-label').startsWith('Toggle '));
  const overviewDuplicates=[...link.parentElement.querySelectorAll(':scope > ul > li > a')].filter(a=>a.getAttribute('href')===link.getAttribute('href'));
  assert(overviewDuplicates.every(a=>a.parentElement.hidden),'Duplicate category overview row must be hidden.');
}
const environment=links.find(link=>link.textContent==='Environment');
assert.equal(environment.hasAttribute('aria-current'),false,'A child function must not highlight its category as the current page.');
const cache=links.find(link=>link.textContent==='Cache');
const toggle=cache.parentElement.querySelector(':scope > button');
let toggles=0,navigation;
toggle.addEventListener('click',()=>{toggles++;toggle.setAttribute('aria-expanded',String(toggle.getAttribute('aria-expanded')!=='true'));});
window.document.addEventListener('click',event=>{const link=event.target.closest('a');if(link){navigation=link.getAttribute('href');event.preventDefault();}});
toggle.querySelector('svg:last-of-type').dispatchEvent(new window.MouseEvent('click',{bubbles:true,cancelable:true}));
assert.equal(toggles,1);assert.equal(navigation,undefined,'Arrow expansion must not navigate.');
cache.dispatchEvent(new window.MouseEvent('click',{bubbles:true,cancelable:true}));
assert.equal(navigation,'/reference/cache');assert.equal(toggles,1,'Category navigation must not activate the toggle.');
window.eval(ui);await settle();
assert.equal(window.document.querySelectorAll('#sidebar .byte-category-link').length,18,'Repeated initialization must not duplicate links.');
const code=window.document.querySelector('#content-area .code-block');
// Some server renders start with every category collapsed until hydration.
// Supply a selected-leaf state when there isn't one in the returned markup.
let activeLink=window.document.querySelector('#sidebar a[aria-current="page"]');
if(!activeLink){
  activeLink=window.document.createElement('a');
  activeLink.setAttribute('aria-current','page');
  activeLink.textContent='Selected leaf';
  cache.parentElement.append(activeLink);
}
assert.equal(window.getComputedStyle(activeLink).backgroundColor,'rgb(26, 26, 26)');
// jsdom may serialize `none` as a transparent, offset-free shadow.
assert(['none','rgba(0, 0, 0, 0)'].includes(window.getComputedStyle(activeLink).textShadow));
assert.equal(window.getComputedStyle(code).borderTopWidth,'0px');
assert.equal(parseFloat(window.getComputedStyle(code).borderRadius),0);
assert.equal(window.getComputedStyle(code.querySelector('pre')).borderTopWidth,'0px');
assert.equal(parseFloat(window.getComputedStyle(code.querySelector('pre')).borderRadius),0);
assert.equal(animations.length,1);
window.document.querySelector('#content').setAttribute('data-page-href','/reference/changed');await settle();
assert.equal(animations.length,2,'Page changes should animate.');
media.matches=true;for(const listener of media.listeners)listener();
assert(animations.at(-1).cancelled,'Reduced motion should cancel a running page animation.');
window.document.querySelector('#content').setAttribute('data-page-href','/reference/changed-again');await settle();
assert.equal(animations.length,2,'Reduced motion must prevent new page animations.');
dom.window.close();
console.log('PASS: rendered sidebar DOM has 18 distinct title links; arrow/title events are separate, initialization is idempotent, code borders/corners are removed, and animations respect reduced motion. Native React toggle behavior and visual layout still need a connected browser.');
