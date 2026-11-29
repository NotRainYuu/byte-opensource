import {categories, contracts} from './catalog.mjs';
import {inventory} from './inventory.mjs';

export const slug = name => name.toLowerCase().replace(/[^a-z0-9_-]+/g, '-').replace(/^-|-$/g, '');
const presentation = {
  cache:['Cache','database','Reference caching and instance comparison.'],
  crypt:['Cryptography','key-round','Encoding, hashing, encryption, and compression.'],
  filesystem:['Filesystem','folder','Read, write, and manage workspace files and assets.'],
  console:['Console','terminal','Console compatibility functions and their return values.'],
  drawing:['Drawing','pencil','Drawing objects and their properties.'],
  input:['Input','mouse','Keyboard, mouse, clipboard, and native dialogs.'],
  instances:['Instances','layers','Instance discovery, UI roots, and native interactions.'],
  reflection:['Reflection','scan','Property access and scriptability.'],
  scripts:['Scripts','file-code','Script bytecode, environments, closures, and GC objects.'],
  signals:['Signals','circle-dot','Signals, connections, and event arguments.'],
  websocket:['WebSocket','zap','WebSocket connections, messages, and lifecycle.'],
  http:['HTTP','globe','HTTP requests and response data.'],
  raknet:['RakNet','network','Outgoing packet callbacks and native transport.'],
  closures:['Closures','code','Compilation, function hooks, and closure inspection.'],
  debug:['Debug','bug','Constants, upvalues, prototypes, and stack inspection.'],
  metatables:['Metatables','braces','Raw metatables, mutability, and thread identity.'],
  runtime:['Environment','earth','Global environments, runtime information, and settings.'],
  dialogs:['File dialogs','folder-open','Native Windows file and folder selection.'],
  oth:['Hooks (oth)','anchor','In-place C function hooks and calls under a constructed call stack.'],
  actors:['Actors','boxes','Actor discovery, running code in Actor VMs, and message channels.'],
};
export const libraries = Object.keys(presentation).map(id=>{
  const [title,icon,description]=presentation[id];
  return {id,title,icon,description,file:categories.find(c=>c[0]===id)[2]};
});

const consoleActions = [
  ['rconsolecreate',['rconsolecreate','consolecreate'],'rconsolecreate(): ()','Compatibility stub for creating a console.','rconsolecreate()'],
  ['rconsoledestroy',['rconsoledestroy','consoledestroy'],'rconsoledestroy(): ()','Compatibility stub for destroying a console.','rconsoledestroy()'],
  ['rconsoleclear',['rconsoleclear','consoleclear'],'rconsoleclear(): ()','Compatibility stub for clearing console output.','rconsoleclear()'],
  ['rconsoleprint',['rconsoleprint','consoleprint'],'rconsoleprint(message: any?): ()','Compatibility stub for writing console output.','rconsoleprint("Example")\nprint("print output appears in the Developer Console (F9)")'],
  ['rconsolesettitle',['rconsolesettitle','rconsolename','consolesettitle'],'rconsolesettitle(title: any?): ()','Compatibility stub for setting a console title.','rconsolesettitle("Example")'],
  ['rconsoleinfo',['rconsoleinfo'],'rconsoleinfo(message: any?): ()','Compatibility stub for informational console output.','rconsoleinfo("Example")'],
  ['rconsoleshow',['rconsoleshow'],'rconsoleshow(): ()','Compatibility stub for showing a console.','rconsoleshow()'],
  ['rconsolehide',['rconsolehide'],'rconsolehide(): ()','Compatibility stub for hiding a console.','rconsolehide()'],
  ['rconsoleinput',['rconsoleinput','consoleinput'],'rconsoleinput(): string','Returns an empty string without reading console input.','local input = rconsoleinput()\nprint(input == "")'],
  ['rconsoleerr',['rconsoleerr'],'rconsoleerr(message: any?): string','Returns an empty string without displaying a console error.','print(rconsoleerr("Example") == "")'],
  ['rconsolewarn',['rconsolewarn'],'rconsolewarn(message: any?): string','Returns an empty string without displaying a console warning.','print(rconsolewarn("Example") == "")'],
];

function extra(library,name,signature,description,example,notes,aliases=[]) {
  return {library,name,signature,description,example,notes,aliases,native:[],page:`reference/${library}/${slug(name)}`};
}
export const objectFunctions = [
  extra('drawing','DrawingObject.Remove','object:Remove(): ()','Removes a Drawing object and releases its rendering resources.','local object = Drawing.new("Text")\nobject.Text = "Example"\nobject:Remove()\nprint(object.__OBJECT_EXISTS)', 'After removal, __OBJECT_EXISTS is false. Most property reads return nil and assignments are ignored. Calling Remove again is safe.', ['DrawingObject.Destroy']),
  extra('websocket','WebSocketObject.Send','socket:Send(data: string, binary: boolean? = false): (boolean, string?)','Sends a text or binary message over an open WebSocket.','local ok, socket = pcall(WebSocket.connect, "ws://127.0.0.1:8765")\nif not ok then warn(socket); return end\nlocal sent, err = socket:Send("hello", false)\nprint(sent, err)\nsocket:Close()', 'Start a WebSocket server on port 8765 before running the example. Payloads over 16 MiB return false, diagnostic. Invalid UTF-8 text is sent as binary. Type errors can raise. Supports socket.Send(data, binary) as well as colon calls.', ['WebSocketObject.send']),
  extra('websocket','WebSocketObject.Close','socket:Close(): ()','Closes the socket and stops its message pump.','local ok, socket = pcall(WebSocket.connect, "ws://127.0.0.1:8765")\nif not ok then warn(socket); return end\nsocket.OnClose:Connect(function(reason) print("Closed", reason) end)\nsocket:Close()', 'Start a local WebSocket server first. Close is idempotent. OnClose usually receives nil for a local close. Backing events are destroyed two Heartbeat frames later.', ['WebSocketObject.close']),
  extra('raknet','RakNetPacket.Block','packet:Block(): ()','Blocks the current native send and skips subsequent send callbacks.','local function blockDuringTest(packet)\n    packet:Block()\nend\n-- Register only while testing a deliberate blocked-send scenario.\nraknet.add_send_hook(blockDuringTest)\nraknet.remove_send_hook(blockDuringTest)', 'Valid only synchronously within a registered send callback. Do not retain the packet userdata or yield. Returning false from the callback does not block a send.'),
  extra('raknet','RakNetPacket.SetData','packet:SetData(data: string | buffer | {number}): ()','Replaces the current outgoing payload.','local function preservePayload(packet)\n    packet:SetData(packet.AsString)\nend\nraknet.add_send_hook(preservePayload)\ntask.delay(5, function() raknet.remove_send_hook(preservePayload) end)', 'Use only inside the synchronous send callback. String and buffer inputs are binary-safe. Byte arrays are read as 1-based numeric sequences with values converted to integers then checked against 0..255.'),
];
for (const [method,description,notes] of [
  ['Fire','Invokes a native connection callback with the supplied arguments.','Resolved callbacks run through the connection dispatcher; unresolved callbacks may do nothing. Do not assume every engine listener exposes a callable Function.'],
  ['Defer','Schedules a resolved connection callback using task.defer.','Unresolved callback pointers cause a no-op. Native connection wrappers are distinct from Signal.new() connections.'],
  ['Disable','Disables the native connection.','Changes the native enabled state to zero. Use Enable to restore the recorded enabled state; assigning Enabled has no effect.'],
  ['Enable','Re-enables the native connection.','Restores the recorded enabled value, or 1 if the recorded value was zero.'],
  ['Disconnect','Disables the connection and removes its wrapper from the cache.','Marks the wrapper invalid without invoking RBXScriptConnection:Disconnect. For permanent cleanup of your own listener, disconnect the original RBXScriptConnection.'],
]) {
  const args=['Fire','Defer'].includes(method)?'...: any':'';
  const call=['Fire','Defer'].includes(method)?'"example"':'';
  objectFunctions.push(extra('signals',`Connection.${method}`,`connection:${method}(${args}): ()`,description,
    `local event = Instance.new("BindableEvent")\nlocal listener = event.Event:Connect(function(value) print(value) end)\nlocal connection = getconnection(event.Event, 1)\nif connection then connection:${method}(${call}) end\ntask.wait()\nlistener:Disconnect()\nevent:Destroy()`,notes));
}

const createSignal = 'local event = Signal.new()';
objectFunctions.push(
  extra('signals','Signal.new','Signal.new(): SignalObject','Creates a pure-Luau event emitter with its own handler list.',`${createSignal}\nlocal connection = event:Connect(function(value) print(value) end)\nevent:Fire("hello")\ntask.wait()\nconnection:Disconnect()\nevent:Destroy()`, 'Signal and signal refer to the same constructor table. Custom Signal objects are separate from native RBXScriptSignal values.', ['Signal.New','signal.new','signal.New']),
  extra('signals','Signal.Connect','event:Connect(callback: function): SignalConnection','Subscribes a callback to a custom Signal emitter.',`${createSignal}\nlocal connection = event:Connect(function(value) print(value) end)\nevent:Fire("hello")\ntask.wait()\nconnection:Disconnect()`, 'The callback is scheduled with task.spawn on each firing while Connected is true. Non-function callbacks raise.', ['SignalObject.connect']),
  extra('signals','Signal.Once','event:Once(callback: function): SignalConnection','Subscribes a callback that runs once.',`${createSignal}\nlocal connection = event:Once(function(value) print(value) end)\nevent:Fire("first")\nevent:Fire("second")\ntask.wait()\nprint(connection.Connected)`, 'The connection disconnects before its first invocation is scheduled, preventing another firing from scheduling it again.', ['SignalObject.once']),
  extra('signals','Signal.Fire','event:Fire(...: any): ()','Schedules all connected custom Signal handlers with the supplied arguments.',`${createSignal}\nevent:Connect(function(value) print(value) end)\nevent:Fire("hello")\ntask.wait()\nevent:DisconnectAll()`, 'Iterates a cloned handler list and uses task.spawn. Fire does not wait for callbacks to finish.', ['SignalObject.fire']),
  extra('signals','Signal.Wait','event:Wait(): ...any','Yields the current coroutine until the next custom Signal firing.',`${createSignal}\ntask.spawn(function()\n    local value = event:Wait()\n    print(value)\nend)\ntask.wait()\nevent:Fire("hello")\ntask.wait()\nevent:Destroy()`, 'Returns the arguments of the next firing. Without a future firing, the coroutine remains suspended. DisconnectAll does not resume waiting coroutines.', ['SignalObject.wait']),
  extra('signals','Signal.DisconnectAll','event:DisconnectAll(): ()','Disconnects every handler attached to a custom Signal emitter.',`${createSignal}\nlocal connection = event:Connect(function() end)\nevent:DisconnectAll()\nprint(connection.Connected)`, 'Clears the handler list without permanently invalidating the emitter. Connect can be used again afterward.', ['SignalObject.Destroy','SignalObject.destroy']),
  extra('signals','SignalConnection.Disconnect','connection:Disconnect(): ()','Disconnects one custom Signal subscription.',`${createSignal}\nlocal connection = event:Connect(function() end)\nconnection:Disconnect()\nprint(connection.Connected)`, 'Idempotent; removes its handler and sets Connected=false. This connection type does not provide native-wrapper Fire/Defer/Enable/Disable methods.', ['SignalConnection.disconnect','SignalConnection.Destroy','SignalConnection.destroy']),
);

const channelNote = 'A channel is `{ Event = RBXScriptSignal, Fire = function(self, ...) }`, backed by a BindableEvent named after the id inside gethui().Channels.';
objectFunctions.push(
  extra('actors','getactors','getactors(): {Actor}','Lists Actor instances in the game, including unparented ones.',
    'for _, actor in ipairs(getactors()) do\n    print(actor:GetFullName())\nend',
    'Searches game:GetDescendants() and getnilinstances(). The list is built on each call.'),
  extra('actors','isparallel','isparallel(): boolean','Reports whether the current code is running in parallel.',
    'print(isparallel()) -- false in the executor environment',
    'Always false in the executor environment. Code started with run_on_actor gets its own isparallel (also task.isparallel) that turns true after task.desynchronize and false again after task.synchronize.'),
  extra('actors','run_on_actor','run_on_actor(actor: Actor, source: string, ...: any): ()','Compiles Luau source and starts it in the Lua VM of an Actor.',
    'local actor = getactors()[1]\nif actor then\n    run_on_actor(actor, [[\n        local message = ...\n        print("inside the actor:", message, isparallel())\n    ]], "hello")\nend',
    'The source runs on a new sandboxed thread in the Actor\'s VM through task.spawn, with ... set to the extra arguments. Booleans, numbers, vectors, strings, Instances, and tables (nested up to 12 levels) are copied across; other values arrive as nil, and table entries holding them are dropped. Byte adds isparallel, a task wrapper that tracks desynchronize/synchronize, and get_comm_channel to that code. If the Actor\'s VM is not found yet, the call yields and retries every 0.25 seconds for up to 5 seconds, then raises `run_on_actor: could not locate the Lua VM of this Actor`. Compile or start failures raise `run_on_actor: <message>`. Errors inside the running code do not reach the caller.'),
  extra('actors','create_comm_channel','create_comm_channel(): (number, CommChannel)','Creates a message channel that code in an Actor can open by its id.',
    'local id, channel = create_comm_channel()\nchannel.Event:Connect(function(...) print("received", ...) end)\n\nlocal actor = getactors()[1]\nif actor then\n    run_on_actor(actor, [[\n        local channel = get_comm_channel(...)\n        channel:Fire("hello from the actor")\n    ]], id)\nend',
    channelNote+' Ids are consecutive numbers starting at 1 for each environment.'),
  extra('actors','get_comm_channel','get_comm_channel(id: number): CommChannel?','Returns a channel created with create_comm_channel.',
    'local id = create_comm_channel()\nlocal channel = get_comm_channel(id)\nchannel:Fire("ping")',
    'In the executor environment this returns the channel object created there, or nil for an unknown id. Inside run_on_actor code, it looks the channel up by name under CoreGui.HiddenUI.Channels and returns a new channel table, or nil when none exists. '+channelNote),
);

export function referenceModel() {
  const {records,hashes}=inventory();
  const entries=[];
  for(const library of libraries) {
    const exports=records.filter(r=>r.file===library.file);
    if(library.id==='console') {
      for(const [name,names,signature,description,example] of consoleActions) {
        const native=exports.filter(r=>names.includes(r.name));
        entries.push({...extra('console',name,signature,description,example,
          'This compatibility stub ignores all arguments. It does not create, modify, display, or read a console. print and warn write to Roblox\'s Developer Console (F9); script errors also appear in Byte\'s Output.',names.filter(n=>n!==name)),native});
      }
      continue;
    }
    const merged=target=>library.id==='crypt'&&['base64_encode','base64_decode'].includes(target)?target.replace('_',''):target;
    const targets=[...new Set(exports.map(r=>merged(r.target)))];
    for(const target of targets) {
      const contract=contracts[`${library.file}:${target}`];
      if(!contract) throw new Error(`Missing contract ${library.file}:${target}`);
      let signature=contract.signature;
      if(library.id==='crypt'&&target==='base64encode') signature=signature.replace('base64encode','base64_encode');
      if(library.id==='crypt'&&target==='base64decode') signature=signature.replace('base64decode','base64_decode');
      const name=signature.slice(0,signature.indexOf('('));
      const native=exports.filter(r=>merged(r.target)===target);
      const example = name==='base64_decode' ? 'local encoded = base64_encode("hello")\nlocal decoded = base64_decode(encoded)\nprint(decoded)' : name==='base64_encode' ? 'local encoded = base64_encode("hello")\nprint(encoded)' : contract.example;
      entries.push({...contract,example,signature,name,library:library.id,native,aliases:native.map(r=>r.name).filter(n=>n!==name),page:`reference/${library.id}/${slug(name)}`});
    }
  }
  entries.push(...objectFunctions.map(entry=>{
    if(entry.name.startsWith('Signal.')&&entry.name!=='Signal.new') {
      const name=entry.name.replace('Signal.','SignalObject.');
      return {...entry,name,page:`reference/${entry.library}/${slug(name)}`};
    }
    return entry;
  }));
  return {entries,records,hashes};
}
