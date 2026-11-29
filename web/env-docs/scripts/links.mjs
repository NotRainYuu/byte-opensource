import path from 'node:path';
import {MdxPath} from '@mintlify/link-rot/dist/graph.js';
import {getBrokenInternalLinks} from '@mintlify/link-rot/dist/static-checking/getBrokenInternalLinks.js';
import {docsRoot} from './inventory.mjs';

// link-rot 3.0.1434 compares URL directory paths containing '/' against native
// filesystem directories containing '\\' on Windows. Normalize only that
// parsed directory before its ordinary resolver runs; no links are ignored.
if(process.platform==='win32') {
  const original=MdxPath.prototype.constructParsedPath;
  MdxPath.prototype.constructParsedPath=function() {
    const result=original.call(this);
    if(typeof result.path.dir==='string'&&result.path.dir)result.path.dir=path.normalize(result.path.dir);
    return result;
  };
}
const broken=await getBrokenInternalLinks(docsRoot,{checkAnchors:true,checkSnippets:true});
if(broken.length) {
  for(const link of broken)console.error(`Broken link: ${link.originalPath}`);
  process.exitCode=1;
}else console.log('PASS: Mintlify link graph contains no broken internal links or anchors.');
