import {mkdirSync,readFileSync,writeFileSync} from 'node:fs';
import path from 'node:path';
import {docsRoot} from './inventory.mjs';
import {libraries,referenceModel} from './reference-model.mjs';
import {signatureParts,argumentDescription,resultFields} from './fields.mjs';
import {supplements} from './supplements.mjs';

const {entries,records,hashes}=referenceModel();
const manifest=[];
function write(file,content) {
  mkdirSync(path.dirname(path.join(docsRoot,file)),{recursive:true});
  writeFileSync(path.join(docsRoot,file),content,'utf8');
}
const quote=value=>JSON.stringify(value);
function frontmatter(title,description,icon) {
  return `---\ntitle: ${quote(title)}\ndescription: ${quote(description)}\n${icon?`icon: ${quote(icon)}\n`:''}---\n\n`;
}
function cards(items,kind='function') {
  return `<div className="byte-${kind}-directory">\n<CardGroup cols={2}>\n${items.map(item=>
    `  <Card title=${quote(item.name||item.title)}${item.icon?` icon=${quote(item.icon)}`:''} href=${quote('/'+item.page)}>\n    ${item.description}\n  </Card>`).join('\n')}\n</CardGroup>\n</div>\n`;
}

const typePages=new Map();
for(const library of libraries) {
  if(!supplements[library.id])continue;
  const page=`reference/${library.id}/types`;
  typePages.set(library.id,page);
  let body=supplements[library.id].replaceAll('/reference/custom-signal','/reference/signals/signalobject');
  body=body.replaceAll('/reference/index','/introduction');
  write(page+'.mdx',frontmatter(`${library.title} types & behavior`, `Object fields, option tables, and behavior for ${library.title}.`)+body);
}
for(const entry of entries) {
  const {arguments:args}=signatureParts(entry.signature);
  let body=frontmatter(entry.name,entry.description);
  body+=`\`\`\`lua\n${entry.signature}\n\`\`\`\n\n---\n\n## Aliases\n\n`;
  body+=entry.aliases.length?entry.aliases.map(alias=>`- \`${alias}\``).join('\n')+'\n':'None.\n';
  body+='\n---\n\n## Arguments\n\n';
  body+=args.length?args.map(arg=>{
    const type=arg.type.replace(/\?$/,'');
    const defaultAttribute=arg.defaultValue!==undefined?` default={${quote(arg.defaultValue)}}`:'';
    return `<ParamField body=${quote(arg.name)} type=${quote(type)}${arg.optional?'':' required'}${defaultAttribute}>\n  ${argumentDescription(entry,arg)}\n</ParamField>`;
  }).join('\n\n')+'\n':'This function takes no arguments.\n';
  body+='\n---\n\n## Returns\n\n';
  const returns=resultFields(entry);
  body+=returns.length?returns.map(field=>
    `<ResponseField name=${quote(field.name)} type=${quote(field.type)}>\n  ${field.description}\n</ResponseField>`).join('\n\n')+'\n':'This function returns no values.\n';
  if(entry.notes!=='Invalid argument types raise a Luau error.')body+='\n'+entry.notes+'\n';
  const related=[];
  if(typePages.has(entry.library))related.push(`[${libraries.find(l=>l.id===entry.library).title} types & behavior](/${typePages.get(entry.library)})`);
  if(entry.name.startsWith('Signal.')||entry.name.startsWith('SignalObject.')||entry.name.startsWith('SignalConnection.'))related.push('[SignalObject](/reference/signals/signalobject)');
  if(related.length)body+='\n**Related types:** '+related.join(' · ')+'.\n';
  body+=`\n---\n\n## Example\n\n\`\`\`lua\n${entry.example}\n\`\`\`\n`;
  write(entry.page+'.mdx',body);
  for(const record of entry.native)manifest.push({...record,page:entry.page,signature:entry.signature});
}

for(const library of libraries) {
  const functions=entries.filter(entry=>entry.library===library.id).sort((a,b)=>a.name.localeCompare(b.name));
  let body=frontmatter(library.title,library.description,library.icon);
  body+=`## Available functions\n\n${cards(functions)}`;
  if(typePages.has(library.id))body+=`\n[View types and behavior](/${typePages.get(library.id)})\n`;
  if(library.id==='signals')body+='\n[SignalObject](/reference/signals/signalobject)\n';
  if(library.id==='runtime')body+='\n[Compatibility aliases](/reference/runtime/compatibility)\n';
  write(`reference/${library.id}/index.mdx`,body);
}

write('introduction.mdx',frontmatter('Introduction','Reference documentation for the Byte Luau environment.','book-open')+
  '## Available functions\n\nBrowse the libraries below. Each function page includes its signature, aliases, arguments, return values, and an example.\n\n'+
  cards(libraries.map(library=>({...library,page:`reference/${library.id}/index`})),'library'));

const config=JSON.parse(readFileSync(path.join(docsRoot,'docs.json'),'utf8'));
config.name='Byte Documentation';
config.navigation={groups:[{group:'API Reference',pages:[
  'introduction',
  ...libraries.map(library=>({group:library.title,icon:library.icon,expanded:false,pages:[
    `reference/${library.id}/index`,
    ...entries.filter(entry=>entry.library===library.id).sort((a,b)=>a.name.localeCompare(b.name)).map(entry=>entry.page),
    ...(typePages.has(library.id)?[typePages.get(library.id)]:[]),
    ...(library.id==='signals'?['reference/signals/signalobject']:[]),
    ...(library.id==='runtime'?['reference/runtime/compatibility']:[]),
  ]})),
]}]};
config.search={prompt:'Search...'};
config.interaction={drilldown:false};
config.api={playground:{display:'none'}};
config.contextual={options:['copy']};
write('docs.json',JSON.stringify(config,null,2)+'\n');
// Mintlify roots force navigation from the entire disclosure button even when
// drilldown is false. Separate title links use this map; groups have no root.
const uiPath=path.join(docsRoot,'ui.js');
const navigationMap=Object.fromEntries(libraries.map(library=>[library.title,`/reference/${library.id}`]));
const uiSource=readFileSync(uiPath,'utf8').replace(/const categoryPages = \/\* BYTE_NAVIGATION \*\/ [^\n]*;/,
  `const categoryPages = /* BYTE_NAVIGATION */ ${JSON.stringify(navigationMap)};`);
write('ui.js',uiSource);
write('api-manifest.json',JSON.stringify({version:'Byte 1.0.22',sourceHashes:hashes,exports:manifest,
  functions:entries.map(entry=>({name:entry.name,page:entry.page,library:entry.library,aliases:entry.aliases,signature:entry.signature}))},null,2)+'\n');
console.log(`Generated ${entries.length} individual function pages, ${libraries.length} library directories, and references for ${records.length} native callable names.`);
