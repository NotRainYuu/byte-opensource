import { readFileSync, readdirSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { createHash } from 'node:crypto';
import path from 'node:path';

export const docsRoot = fileURLToPath(new URL('../', import.meta.url));
export const root = path.resolve(docsRoot, '..');
export const libraryRoot = path.join(root, 'Roblox/Environment/Libraries');

// Keep offsets stable when removing comments; strings and embedded Luau survive.
function withoutComments(source) {
  return source.replace(/"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|\/\/[^\n]*|\/\*[\s\S]*?\*\//g,
    token => token.startsWith('//') || token.startsWith('/*') ? token.replace(/[^\n]/g, ' ') : token);
}

export function inventory() {
  const records = [];
  const hashes = {};
  const initialization = readFileSync(path.join(root,'Roblox/Environment/Environment.cpp'),'utf8');
  const filesByNamespace = {Closures:'Closures.hpp', Http:'Http.hpp', Miscellaneous:'Misc.hpp', Filesystem:'Filesystem.hpp', Crypt:'Crypt.cpp', Cache:'Cache.hpp', Metatable:'Metatable.hpp', Drawing:'Drawing.hpp', Script:'Script.hpp', Instance:'Instance.hpp', Debug:'Debug.hpp', Reflection:'Reflection.hpp', Input:'Input.hpp', Signals:'Signal.hpp', Websocket:'Websocket.hpp', FileDialog:'FileDialog.hpp', Raknet:'Raknet.hpp', RConsole:'RConsole.hpp', Actors:'Actors.hpp', Oth:'Oth.hpp'};
  const order = [...withoutComments(initialization).matchAll(/(\w+)::RegisterLibrary\(L\)/g)].map(m=>{
    if(!filesByNamespace[m[1]]) throw new Error(`New registered library ${m[1]} needs an inventory/category mapping.`);
    return filesByNamespace[m[1]];
  });
  hashes['Environment.cpp'] = createHash('sha256').update(initialization).digest('hex');
  hashes['Shared/Shared.hpp'] = createHash('sha256').update(readFileSync(path.join(root,'Roblox/Shared/Shared.hpp'),'utf8')).digest('hex');
  for (const relative of ['WebSocket/Transport.hpp','Helper/Sha3.hpp']) {
    hashes[relative]=createHash('sha256').update(readFileSync(path.join(root,'Roblox/Environment',relative),'utf8')).digest('hex');
  }
  for (const file of readdirSync(libraryRoot).filter(f => /\.(hpp|cpp)$/.test(f)).sort()) {
    const source = readFileSync(path.join(libraryRoot, file), 'utf8');
    const clean = withoutComments(source);
    const registration = clean.lastIndexOf('void RegisterLibrary');
    if (registration < 0 || file === 'Crypt.hpp' || !order.includes(file)) continue;
    hashes[file] = createHash('sha256').update(source).digest('hex');
    const tail = clean.slice(registration);
    let table = '';
    if (file === 'Debug.hpp') table = 'debug';
    if (file === 'Cache.hpp') table = 'cache';
    if (file === 'Http.hpp') table = 'http';
    if (file === 'Raknet.hpp') table = 'raknet';
    if (file === 'Oth.hpp') table = 'oth';
    for (const match of tail.matchAll(/Utils::Add(Table)?Function\(\s*L,\s*\(?"([^"]+)"\)?,\s*([\w:]+)\s*\)/g)) {
      let prefix = match[1] ? table : '';
      if (file === 'Crypt.cpp' && match[1]) {
        const before = tail.slice(0, match.index);
        prefix = before.includes('"base64"));') ? 'crypt' : 'base64';
        const nested = before.indexOf('Utils::AddTableFunction(L, "lz4decompress", lz4decompress);');
        if (nested >= 0 && before.slice(nested).includes('lua_newtable')) prefix = 'crypt.base64';
      }
      if (match[2].startsWith('_byte_')) continue; // internal bootstrap helpers, not public API
      const target = match[3].split('::').at(-1);
      const name = prefix ? `${prefix}.${match[2]}` : match[2];
      const offset = registration + match.index;
      const definition = clean.search(new RegExp(`\\bint\\s+${target}\\s*\\(`));
      records.push({ file, target, name, line: source.slice(0, offset).split('\n').length,
        definitionLine: definition < 0 ? null : source.slice(0, definition).split('\n').length });
    }
    if (file === 'RConsole.hpp') {
      for (const match of tail.matchAll(/"((?:rconsole|console)[a-z]+)"/g)) {
        const name = match[1];
        records.push({ file, target: /(?:input|err|warn)$/.test(name) ? 'NoopString' : 'Noop', name,
          line: source.slice(0, registration + match.index).split('\n').length, definitionLine: null });
      }
    }
    if (file === 'Drawing.hpp') records.push({file, target:'L_New', name:'Drawing.new', line: source.slice(0, registration).split('\n').length, definitionLine:null});
    if (file === 'Websocket.hpp') {
      for (const ns of ['WebSocket', 'websocket']) for (const method of ['connect', 'Connect', 'new', 'New'])
        records.push({ file, target:'Connect', name:`${ns}.${method}`, line:source.slice(0, registration).split('\n').length, definitionLine:null });
    }
  }
  // Resolve duplicate globals using Environment.cpp's registration order.
  const winners = new Map();
  for (const record of [...records].sort((a,b)=>order.indexOf(a.file)-order.indexOf(b.file))) winners.set(record.name,record);
  return { records: records.filter(r => winners.get(r.name) === r), hashes };
}
