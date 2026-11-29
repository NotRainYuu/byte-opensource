export function signatureParts(signature) {
  const start=signature.indexOf('(');
  let depth=0,stop=-1;
  for(let i=start;i<signature.length;i++) {
    if(signature[i]==='(')depth++;
    if(signature[i]===')'&&--depth===0){stop=i;break;}
  }
  if(stop<0)throw new Error(`Invalid signature: ${signature}`);
  return {arguments:split(signature.slice(start+1,stop)).map(raw=>{
    const index=raw.indexOf(':');
    const name=raw.slice(0,index).trim();
    const typed=raw.slice(index+1).trim();
    const [type,defaultValue]=typed.split(/\s*=\s*/);
    return {name,type:type.trim(),defaultValue,optional:type.trim().endsWith('?')||defaultValue!==undefined||name==='...'};
  }),result:signature.slice(stop+1).replace(/^:\s*/,'')};
}
export function split(text) {
  if(!text.trim())return [];
  const result=[];let depth=0,part='';
  for(const ch of text) {
    if('({['.includes(ch))depth++;
    if(')}]'.includes(ch))depth--;
    if(ch===','&&depth===0){result.push(part.trim());part='';}else part+=ch;
  }
  result.push(part.trim());return result;
}

const descriptions={
  fn:'The function to inspect or wrap.', target:'The function to inspect, or a positive stack level identifying a caller.',
  replacement:'The replacement callback. Keep the returned original function when delegating calls.',
  source:'Luau source text.', chunkName:'The name attached to the compiled chunk for diagnostics.',
  thread:'The coroutine whose environment, script association, or stack is inspected.',
  path:'A UTF-8 path relative to the Byte workspace.', filename:'The output filename.',
  data:'The input bytes as a binary-safe Luau string.', encoded:'Base64-encoded text to decode.',
  ciphertext:'The Base64-encoded ciphertext returned by crypt.encrypt.', key:'The key used by the operation.',
  iv:'The Base64-encoded initialization vector.', mode:'The encryption mode; this implementation supports CBC only.',
  algorithm:'The digest algorithm name. See the supported values under Returns.',
  size:'The requested size.', url:'The endpoint URL, including its protocol.', body:'The request body.',
  options:'The options table for this operation.', kind:'The object category to match: exactly "function" or "table".',
  returnOne:'When true, return the first matching object instead of an array.',
  includeTables:'Whether to include tables in addition to the other collected GC object types.',
  instance:'The Roblox Instance to operate on.', old:'The Instance whose cached wrapper entry is replaced.',
  new:'The replacement Instance wrapper.', a:'The first Instance.', b:'The second Instance.',
  script:'The script Instance to inspect.', module:'The ModuleScript to inspect.', receiver:'The Roblox receiver, normally game.',
  assetId:'The local asset identifier or URI to load.', property:'The case-sensitive property name.',
  member:'The case-sensitive callback member name, such as OnInvoke.', prompt:'The ProximityPrompt Instance.',
  duration:'The hold duration in seconds.', detector:'The ClickDetector Instance.', distance:'The distance passed to the native click handler.',
  event:'The native RBXScriptSignal to inspect or invoke.', toggle:'Touch state: conventionally 0 for begin and 1 for end.',
  identity:'The numeric thread identity.', value:'The value used by this operation.', mt:'The metatable to assign.',
  readonly:'Whether the table should reject writes.', untouched:'The safe-environment flag to assign.', enabled:'Whether the reflected property should be scriptable.',
  method:'The case-sensitive metamethod or namecall method name.', name:'The existing engine flag name.', fps:'A finite integer FPS cap.',
  level:'The stack-frame level to inspect. See this function\'s frame-numbering rules below.', index:'A 1-based slot index.',
  active:'Select the active prototype mode. The behavior differs between getproto and getprotos.',
  field:'The metadata field to change.', hidden:'Whether Byte\'s traceback should omit the closure.',
  message:'The message or diagnostic prefix.', callback:'The callback to register. Keep the same function object for removal.',
  object:'The Drawing userdata to inspect or modify.', class:'The Drawing class name, with exact capitalization.',
  keycode:'A Windows virtual-key code.', x:'The horizontal position in Roblox client-area pixels.', y:'The vertical position in Roblox client-area pixels.',
  dx:'The horizontal cursor delta.', dy:'The vertical cursor delta.', delta:'The raw Windows wheel delta; 120 usually represents one notch.',
  text:'The text to display or copy.', caption:'The message-box title.', flags:'Numeric Windows message-box flags.',
  title:'The native dialog title.', filter:'A NUL-separated Win32 filter string containing label/pattern pairs.',
  binary:'Whether to send a binary frame. Invalid UTF-8 text is automatically sent as binary.',
  priority:'The packet priority, from 0 to 3.', reliability:'The packet reliability, from 0 to 7.', channel:'The ordering channel, from 0 to 31.',
  '...':'Arguments forwarded to the callbacks or native event.',
  hook:'The Lua function that runs in place of the hooked function.',
  callstack:'An array of `{ func, currentline }` frame records; callstack[1] is the frame directly below fn.',
  actor:'The Actor whose Lua VM runs the code.',
  id:'The channel id returned by create_comm_channel.',
};
const overrides={
  'crypt.encrypt.key':'A Base64-encoded key that decodes to exactly 32 bytes.',
  'crypt.decrypt.key':'The same Base64-encoded 32-byte key used for encryption.',
  'crypt.encrypt.iv':'Optional Base64 IV. Omit it to generate one; a supplied IV must decode to at least 16 bytes.',
  'crypt.decrypt.iv':'The Base64 IV returned by crypt.encrypt; at least 16 decoded bytes are required.',
  'crypt.hmac.key':'The raw HMAC key bytes. The key is not implicitly Base64-decoded.',
  'crypt.generatebytes.size':'The number of random bytes before encoding. Converted to an integer, then checked against 0..1048576.',
  'crypt.random.size':'The number of raw random bytes. Numeric input is converted to an integer before the non-negative check.',
  'Drawing.new.class':'One of Line, Text, Circle, Square, Triangle, Quad, or Image.',
  'request.options':'An HttpRequest table containing Url, Method, Headers, Cookies, and Body. See Related types.',
  'filtergc.options':'The function/table filter criteria. See Filter options under Related types.',
  'gethiddenproperty.property':'The reflected property name, with exact capitalization.',
  'fireclickdetector.event':'One of MouseClick, RightMouseClick, MouseHoverEnter, or MouseHoverLeave.',
  'debug.getstack.index':'A 1-based register slot, or -1 to return all frame slots.',
  'debug.setstack.index':'A verified 1-based register slot in an active Lua frame.',
  'RakNetPacket.SetData.data':'Replacement bytes as a string, buffer, or 1-based numeric byte array.',
  'raknet.send.data':'A nonempty valid protocol payload as a string, buffer, or 1-based numeric byte array.',
  'WebSocket.connect.url':'A ws:// or wss:// endpoint. The server must accept a WebSocket handshake.',
  'keypress.key':'A Windows virtual-key code, such as 0x41 for A; not Enum.KeyCode.',
  'keytap.key':'A Windows virtual-key code, such as 0x41 for A; not Enum.KeyCode.',
  'keyrelease.key':'The Windows virtual-key code previously passed to keypress.',
  'isreadonly.value':'The table whose readonly flag is queried.',
  'setreadonly.value':'The table whose readonly flag is changed.',
  'isuntouched.value':'The table whose native safeenv flag is queried.',
  'setuntouched.value':'A table, thread, or function whose environment safeenv flag is changed.',
  'setrenderproperty.value':'The new value for the selected drawing property.',
  'sethiddenproperty.value':'The new value, matching the reflected property\'s type.',
  'debug.setconstant.value':'The replacement constant; its type must match the existing slot.',
  'debug.setupvalue.value':'The replacement captured value.',
  'debug.setstack.value':'The replacement register value.',
  'debug.setinfo.value':'The new metadata field value.',
  'setfflag.value':'A boolean, number, or string accepted by the named native flag.',
  'hooksignal.callback':'Called as callback(info, ...) before each hooked listener runs. Return true to let it run, plus optional replacement arguments.',
  'trampoline_call.fn':'The function to call on the prepared thread.',
  'trampoline_call.options':'Optional TrampolineOptions: thread, identity, env, and script. See the notes below.',
  'trampoline_call....':'Arguments passed to fn.',
  'run_on_actor.source':'Luau source to compile and run in the Actor\'s VM.',
  'run_on_actor....':'Values passed to the code as ...; see the notes for which types are copied.',
  'raknet.probe.enabled':'Pass false to remove the probe; omit or pass true to install it.',
  'firetouchinterest.toggle':'Touch state: 0 or false to begin, 1 or true to end, by the usual convention.',
};
export function argumentDescription(entry,arg) {
  if(entry.library==='console')return 'Optional compatibility argument; ignored by this stub.';
  if(arg.name==='target'&&arg.type==='function')return 'The function whose hook is installed, restored, or queried.';
  if(arg.name==='value'&&entry.name==='setrawmetatable')return 'The object whose raw metatable is replaced.';
  if(arg.name==='value'&&entry.name==='getrawmetatable')return 'The object whose raw metatable is queried.';
  const description=overrides[`${entry.name}.${arg.name}`]||descriptions[arg.name];
  if(!description)throw new Error(`Missing argument description ${entry.name}.${arg.name}`);
  return description;
}

const returns={
  'base64_decode':['data','The decoded bytes as a binary-safe Luau string.'],
  'base64_encode':['encoded','The Base64-encoded input bytes.'],
  'crypt.generatebytes':['encoded','Base64 text containing the generated random bytes.'],
  'crypt.generatekey':['key','A Base64-encoded 32-byte key.'],
  'crypt.random':['bytes','Raw random bytes, without Base64 encoding.'],
  'crypt.hash':['digest','The hexadecimal digest of the input bytes.'],
  'crypt.hmac':['digest','The Base64-encoded HMAC-SHA256 digest.'],
  'crypt.decrypt':['data','The decrypted plaintext bytes.'],
  'getfunctionhash':['hash','The function\'s prototype-derived SHA384 digest.'],
  'getscripthash':['hash','The script bytecode hash, or nil when it cannot be read.'],
  'getscriptbytecode':['bytecode','The decoded script bytecode, or nil when unavailable.'],
  'decompile':['source','The decompiled source or a commented diagnostic string.'],
  'request':['response','An HttpResponse table, or a diagnostic string on transport failure.'],
  'HttpGet':['body','The response body, or a Luau comment string describing the failure.'],
  'HttpPost':['body','The response body, or a Luau comment string describing the failure.'],
  'HttpPostAsync':['body','The response body, or a Luau comment string describing the failure.'],
  'readfile':['data','The file bytes.'],
  'getcustomasset':['uri','The registered local asset URI.'],
  'getexecutorname':['name','The executor name: Byte.'],
  'gethwid':['identifier','A 64-character uppercase hexadecimal SHA-256 digest, or the literal "cheater" when Windows hardware-profile lookup fails.'],
  'getidentity':['identity','The calling thread\'s identity, or 0 when metadata is absent.'],
  'getfpscap':['fps','The configured FPS cap, or its raw string when numeric parsing fails.'],
  'getfflag':['value','The flag\'s current value as a string.'],
  'setfflag':['success','The native flag update result.'],
  'setfpscap':['success','The native FPS-flag update result.'],
  'sethiddenproperty':['hiddenWrite','True only when the value was set and the property was previously non-scriptable.'],
  'setscriptable':['previous','The previous scriptability state; false can also indicate a resolution/write failure.'],
  'hookfunction':['original','The original callable for delegation or restoration.'],
  'hookmetamethod':['original','The original metamethod callable.'],
  'restorefunction':['restored','The managed hook restoration result.'],
  'clonefunction':['copy','A separate function closure referring to the captured state.'],
  'newcclosure':['wrapped','A C-closure wrapper, or an already suitable C closure.'],
  'newlclosure':['wrapped','A Lua closure, wrapping the input when needed.'],
  'Drawing.new':['object','The newly created Drawing userdata. It is initially invisible.'],
  'WebSocket.connect':['socket','The connected socket facade with Send, Close, OnMessage, and OnClose.'],
  'Signal.new':['event','A new custom emitter with an empty handler list.'],
  'SignalObject.Connect':['connection','A custom connection with Connected=true.'],
  'SignalObject.Once':['connection','A custom connection that disconnects before its first callback.'],
  'SignalObject.Wait':['arguments','The values passed to the next firing.'],
  'getgenv':['environment','The shared Byte executor environment table.'],
  'getrenv':['environment','The cached shallow clone of the main Roblox global environment.'],
  'getreg':['registry','The live VM registry table.'],
  'debug.getregistry':['registry','The live VM registry table.'],
  'getmenv':['environment','The returned module value\'s environment, or nil when unavailable.'],
  'gettenv':['environment','The thread\'s global environment, or nil if it cannot be resolved.'],
  'getsenv':['environment','The matching script thread\'s globals, or nil when unavailable.'],
  'getscriptfromthread':['script','The associated script Instance, or nil when metadata is absent or expired.'],
  'getcallingscript':['script','The first non-nil script value found while walking caller environments, or nil.'],
  'getscriptclosure':['closure','The loaded script closure, or nil on a read/load failure.'],
  'getnamecallmethod':['method','The current namecall method name, or nil if no atom is set.'],
  'getrawmetatable':['metatable','The raw metatable, or nil if there is none.'],
  'setrawmetatable':['value','The original value after its raw metatable is set.'],
  'debug.getmetatable':['metatable','The raw metatable, or nil if there is none.'],
  'debug.setmetatable':['metatable','The supplied metatable argument, including nil when removing it.'],
  'debug.getinfo':['info','Function metadata including source, name, line numbers, parameter/upvalue counts, and func.'],
  'debug.getproto':['prototype','A cloned nested closure, live matching closures in active mode, or nil.'],
  'debug.getprotos':['prototypes','A 1-based prototype list: lightuserdata by default, constructed closures in active mode.'],
  'debug.getupvalues':['upvalues','A 1-based table of captured values. Nil slots may leave holes.'],
  'debug.getupvalue':['value','The captured value at the selected upvalue index.'],
  'debug.setupvalue':['function','The resolved target function after its upvalue is changed.'],
  'debug.getconstants':['constants','A 1-based constant table. Nil, function, and table slots are represented as nil and may leave holes.'],
  'debug.getconstant':['constant','The constant in the selected slot, or nil for a function/table constant.'],
  'debug.getstack':['slots','One register value, or all selected frame slots when index is -1 or omitted.'],
  'debug.getcallstack':['frames','An array of DebugInfo records for the inspected thread\'s call frames.'],
  'traceback':['traceback','The Byte-formatted stack trace, including the optional prefix.'],
  'getrendersteppedlist':['bindings','An array of tracked Name, Priority, Function, and Thread records.'],
  'getinstances':['instances','The instance wrappers discoverable through this VM\'s native registry.'],
  'getnilinstances':['instances','Cached instances with Parent=nil, or nil if the cache is unavailable.'],
  'getscripts':['scripts','Live script Instances discoverable in this client VM.'],
  'getrunningscripts':['scripts','Unique script Instances associated with live VM threads.'],
  'getloadedmodules':['modules','Unique ModuleScript values found in live function environments.'],
  'getgc':['objects','An array of live GC objects; tables are included only when requested.'],
  'filtergc':['matches','An array of matches, or the first match/nil when returnOne is true. The predicate overload always returns an array.'],
  'getcallbackvalue':['callback','The resolved callback function, or nil if it cannot be found.'],
  'getconnections':['connections','Native connection-wrapper tables for the supplied signal.'],
  'getconnection':['connection','The selected 1-based native connection wrapper, or nil if no entry exists.'],
  'getsignalwhitelist':['entries','An array of Event/Parent class-name records from the static whitelist.'],
  'getsignalargumentsinfo':['arguments','An array of parameter Name/Type records from the signal descriptor.'],
  'getsignalarguments':['names','An array of signal parameter names, not values from a previous firing.'],
  'getproximitypromptduration':['duration','The prompt\'s HoldDuration, or 0 for invalid input.'],
  'cache.validate':['valid','True when a usable native pointer is present and its wrapper is cached.'],
  'saveinstance':['saved','True when the output file was opened and written; false if it could not be opened.'],
  'openfiledialog':['path','The selected absolute file path, or nil on cancel/native failure.'],
  'openfilesdialog':['paths','An array of absolute selected paths; empty on cancel/native failure.'],
  'openfolderdialog':['path','The selected absolute folder path, or nil on cancel/native failure.'],
  'savefiledialog':['path','The selected absolute destination path, or nil on cancel/native failure. No file is written.'],
  'messagebox':['result','The numeric Win32 dialog result, such as 1 for OK.'],
  'listfiles':['paths','Workspace-relative immediate child paths of the selected directory.'],
  'GetObjects':['objects','An array containing the Instance loaded through InsertService.LoadLocalAsset.'],
  'issignalhooked':['hooked','True when hooksignal has registered a callback for this signal.'],
  'raknet.debug':['info','A table of hook state, counters, and the last captured packet\'s addresses. See the notes for its fields.'],
  'raknet.probe':['installed','Whether the probe is installed, or true after removing it.'],
  'oth.hook':['hooked','The target function itself, now hooked.'],
  'oth.unhook':['removed','True when a hook was removed; false when target was not hooked.'],
  'oth.is_hooked':['hooked','Whether target currently has an oth hook.'],
  'oth.get_hook':['hook','The installed hook wrapper, or nil when target is not hooked.'],
  'oth.replace_hook':['replaced','Always true; failures raise instead.'],
  'oth.get_root_callback':['original','A function that calls the original, or nil outside a hook thread.'],
  'oth.is_hook_thread':['inside','Whether the current thread is running an oth hook.'],
  'oth.get_original_thread':['caller','The thread that called the hooked function, or nil outside a hook.'],
  'getactors':['actors','Every Actor found in the game and among unparented instances.'],
  'isparallel':['parallel','Always false in the executor environment.'],
  'get_comm_channel':['channel','The channel table, or nil for an unknown id.'],
  'gethui':['parent','The HiddenUI Folder under CoreGui, created on first use.'],
};
const tuples={
  'identifyexecutor':[['name','The executor name: Byte.'],['version','The executor version string.']],
  'loadstring':[['compiled','The compiled function, or nil on failure.'],['error','A diagnostic on failure; absent on success.']],
  'loadfile':[['compiled','The compiled chunk, or nil on compilation failure.'],['error','A diagnostic on compilation failure; absent on success.']],
  'dofile':[['result','No return values after successful execution; nil on compilation failure.'],['error','A compilation diagnostic when the chunk could not be compiled.']],
  'crypt.encrypt':[['ciphertext','The Base64-encoded AES-256-CBC ciphertext.'],['iv','The Base64 IV to preserve for decryption.']],
  'gethiddenproperty':[['value','The reflected value, or nil when the read fails.'],['hidden','Whether the property was non-scriptable; not a success flag.']],
  'WebSocketObject.Send':[['success','True when the native send succeeds.'],['error','A diagnostic when the native send returns false.']],
  'trampoline_call':[['ok','True when fn returned normally, false when it raised.'],['...','fn\'s return values, or the error value when ok is false.']],
  'create_comm_channel':[['id','The new channel id.'],['channel','The channel table with Event and Fire.']],
};
export function resultFields(entry) {
  const {result}=signatureParts(entry.signature);
  if(result==='()')return [];
  const types=result.startsWith('(')&&result.endsWith(')')?split(result.slice(1,-1)):[result];
  return types.map((type,i)=>{
    const [name,description]=tuples[entry.name]?.[i]||returns[entry.name]||['result', type==='boolean'?'Whether the queried condition holds.':type.startsWith('{')?'A 1-based table of returned values.':`The ${type.replace(/[{}?]/g,'')} value returned by this operation.`];
    return {name,description,type};
  });
}
