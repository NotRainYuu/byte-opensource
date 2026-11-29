export const supplements = {
http: `
## Request options

| Field | Type | Default / behavior |
| --- | --- | --- |
| Url | string | Required; starts with http:// or https:// |
| Method | string | GET; case-insensitive GET, HEAD, POST, PUT, DELETE, OPTIONS |
| Headers | table of string keys and values | Optional; Content-Length cannot be overridden |
| Cookies | table of string keys and values | Optional |
| Body | string | Optional; rejected for GET/HEAD |

There is no implemented Timeout, Redirect, or PATCH option in this wrapper. Unsupported methods raise. Non-table Headers/Cookies and non-string Body are ignored by the native parser rather than validated as a full schema.

## Response table

| Field | Type | Meaning |
| --- | --- | --- |
| Success | boolean | HTTP status is 200 through 299 |
| StatusCode | number | Numeric HTTP status |
| StatusMessage | string | Built-in reason phrase; empty when unknown |
| Headers | table | Response header names to values; do not depend on case |
| Cookies | table | Response cookie names to values |
| Body | string | Binary-safe response body |

HTTP errors such as 404 produce a table with Success=false. Transport failures can return a string. Wrap the call in pcall for validation errors and test the result type before indexing it.

The wrapper adds executor identity/fingerprint headers; endpoints whose URL contains luarmor.net or eclipsehub.xyz use Seliware-branded headers in this snapshot. This is observable behavior, not a different executor implementation. HTTP helper calls may also add session/place/game headers; those values depend on the native game-value checks.

Use the global HttpPost(url, body) form. In receiver style, HttpPost(game, url, body) tests argument 2 first and can send url as the body. For JSON or explicit headers use request.
`,
scripts: `
## filtergc options

| Mode | Option | Contract |
| --- | --- | --- |
| function | Name: string | Match function debug name |
| function | Hash: string | Match Byte function hash |
| function | Constants: table | Required constant values |
| function | Upvalues: table | Required upvalue values |
| function | IgnoreExecutor: boolean | Defaults to true; false includes Byte-owned functions |
| table | Keys: table | Required keys |
| table | Values: table | Required values |
| table | KeyValuePairs: table | Required key/value associations |
| table | Metatable: table | Required metatable identity |

All supplied criteria must pass. Hash/constants/upvalue filters exclude C closures. Function mode writes IgnoreExecutor=true into an options table when that field is nil. Pass a mutable table.

The callback overload is filtergc(function(value) return predicateResult end). It scans with tables included, collects truthy matches, ignores predicate errors, and always returns an array. The third returnOne argument applies only to the string-mode overload.

Scanning GC is synchronous and VM-local. Prefer one bounded scan at setup, retain the values you need, and invalidate your own caches when the environment changes.
`,
debug: `
## DebugInfo

getinfo and getcallstack entries expose source, short_src, what, linedefined, currentline, nups, is_vararg, numparams, name, and func. what identifies Lua/C; is_vararg is a numeric VM field in this implementation. Missing or optimized metadata can be empty or less informative.

## Levels, slots, and prototype values

Most function-or-level selectors require a positive level. validlevel checks a native count starting at zero. getstack/setstack use their own visible-frame resolver, skip selected executor frames, and use zero-based frame levels with 1-based register indexes. These numbering systems are not interchangeable.

Prefer an explicit function for constants/upvalues/prototypes. Use pairs when enumerating returned slot tables: nil constants and upvalues may leave holes. Changing a prototype constant can affect other closures sharing that prototype.

getproto(fn, index, true) searches for existing matching closures. getprotos(fn, true) constructs new closures instead. getprotos(fn) returns lightuserdata, whereas getproto(fn, index) returns a cloned closure. Neither newly constructed form guarantees valid captured upvalues for execution.

The native registration copies the main Roblox debug table into Byte's table after installing custom entries. A copied key with the same name can overwrite a custom entry. The reference describes custom implementations and global aliases; runtime debug table contents should be feature-probed. Standard debug.info/profilebegin/profileend depend on the host table and are documented by Roblox, rather than promised as Byte exports.
`,
instances: `
## saveinstance serialization contract

The current serializer visits game and children and emits Instance.new plus Name. For the listed part classes (Part, MeshPart, UnionOperation, SpawnLocation, WedgePart, CornerWedgePart), it also attempts Position, Size, BrickColor, and Anchored. It does not emit Parent assignments, full properties, script Source, attributes, tags, constraints, or a binary place format.

Some emitted classes are not constructible with Instance.new, so the generated text is not guaranteed to recreate a working place. The first Instance argument does not select a subtree. Options other than second-argument FileName are not implemented. saveinstance uses its own native output-path handling, unlike the workspace resolver used by readfile/writefile; use a simple filename in the workspace.
`,
filesystem: `
## Workspace and lifecycle

Relative paths resolve under %LOCALAPPDATA%\\ByteInternal\\Workspace. Forward/back slashes are accepted. Nil/empty paths select the root where the operation permits it. Absolute/UNC/drive paths and traversal outside the root are rejected. listfiles returns immediate children with workspace-relative names. File content APIs are binary-safe strings; paths are decoded as UTF-8.

writefile and appendfile create parent directories. makefolder creates folders; delfolder recursively removes contents and cannot remove the workspace root. The normal failure path calls the environment error function; if that function is absent, filesystem failures can return nil, message instead.

AutoExecute files are read from %LOCALAPPDATA%\\ByteInternal\\AutoExecute after environment bootstrap. The bootstrap hides its one-shot readiness callback. These lifecycle helpers are internal, not script APIs.

Only immediate regular files with the exact lowercase extensions .txt, .lua, and .luau are queued for AutoExecute. Files are sorted by filename before submission; subdirectories are not traversed, empty/unreadable files are skipped, and queue order does not promise completion order for yielding scripts.

## Blocked write extensions

writefile/appendfile reject the final extension case-insensitively:

~~~text
.exe .dll .bat .cmd .vbs .ps1 .msi .scr .com .pif .sh .cpl .msc
.js .jse .wsf .wsh .hta .scf .lnk .zip .rar .7z .cab .iso .img
.xml .msp .reg .py .pyc .pyw .rb .pl .php .jar .sys .drv .ocx
.psd1 .vbe .inf .url .ts .tar .gz .xz .bz2 .tgz .wim .docm .pptm
~~~

Use .lua/.luau for source, .json for settings, and real supported media extensions for assets. Native file dialogs select absolute paths but do not grant filesystem APIs access outside this root.
`,
signals: `
## Native Connection wrappers

These are tables returned by getconnections, not the custom Signal connection type.

| Member | Type / call | Behavior |
| --- | --- | --- |
| Enabled | boolean or nil | Connection's current enabled state |
| ForeignState | boolean or nil | Whether the native thread belongs to another VM |
| LuaConnection | boolean or nil | Whether a Lua callback/wait slot is discoverable |
| Function | function or nil | Resolved callback |
| Thread | thread or nil | Resolved thread; foreign threads may not be exposed |
| Fire | connection:Fire(...) | Invokes this connection with arguments |
| Defer | connection:Defer(...) | Defers callback invocation |
| Disable | connection:Disable() | Temporarily disables the connection |
| Enable | connection:Enable() | Re-enables it |
| Disconnect | connection:Disconnect() | Disables it, marks the wrapper invalid, and removes its cache entry |

Use colon calls for wrapper methods. Unresolved/disconnected wrapper fields can be nil, and method access can resolve to a no-op. Do not assume every engine listener has a callable Function. Inspecting a connection is separate from permission to read a foreign VM's thread.

The wrapper's Disconnect does not call the native RBXScriptConnection:Disconnect and is not a guarantee of permanent engine disconnection. If you own the original RBXScriptConnection, use its Disconnect for permanent cleanup. Assigning Enabled does not change the native state: the wrapper's __newindex ignores assignments; use Disable/Enable.

For a native BindableEvent you created, an inspection pattern is:

~~~lua
local event = Instance.new("BindableEvent")
local listener = event.Event:Connect(function(value) print(value) end)
local connection = getconnection(event.Event, 1)
if connection then
    connection:Disable()
    connection:Enable()
    connection:Fire("direct callback")
    connection:Defer("deferred callback")
end
task.wait()
listener:Disconnect()
event:Destroy()
~~~

For the separate pure-Luau event emitter and all its methods, see [Custom Signal](/reference/custom-signal).
`,
websocket: `
## Socket fields and methods

| Member | Signature / type | Behavior |
| --- | --- | --- |
| Send / send | socket:Send(data: string, binary: boolean? = false): (boolean, string?) | Returns true, or false plus native diagnostic |
| Close / close | socket:Close(): () | Closes once, stops the pump, and fires OnClose |
| OnMessage / onMessage | RBXScriptSignal | Callback(data: string, binary: boolean) |
| OnClose / onClose | RBXScriptSignal | Callback(reason: string?) |

Send supports both socket:Send(data, binary) and socket.Send(data, binary). Maximum send payload is 16 MiB. Invalid UTF-8 in a text payload is automatically sent as binary. Native argument type errors can still raise; a false result is not the only error path.

OnMessage/OnClose are BindableEvent-backed signals. Native snapshots are polled on Heartbeat. Close is idempotent; local Close usually fires a nil reason. The backing events are destroyed two heartbeat frames later so deferred listeners can receive close notifications. Retain the socket while in use; its weak-reference pump closes abandoned sockets.

WebSocket.Version is 2.0-rewrite. No public open/poll transport-token functions, reconnect option, timeout option, headers option, or connection-state property are registered by this facade. connect/Connect/new/New exist in both WebSocket and websocket namespaces.
`,
raknet: `
## Callback packet contract

| Member | Type / call | Behavior |
| --- | --- | --- |
| PacketId | number | First payload byte, or 0 if empty |
| Size | number | Current byte count |
| Priority | number | Native send priority |
| Reliability | number | Native send reliability |
| OrderingChannel | number | Native ordering channel |
| AsString | string | Copy of the current payload bytes |
| AsBuffer | buffer | Copy of the current payload bytes |
| AsArray | array of numbers | 1-based byte copy |
| Block | packet:Block(): () | Blocks the send and skips later callbacks |
| SetData | packet:SetData(data: string or buffer or byte array): () | Replaces the current payload for subsequent callbacks/send |

AsString, AsBuffer, and AsArray are properties, not methods. Read them without parentheses. Packet userdata points to a native stack context and is valid only during the synchronous callback. Copy AsString or AsBuffer before storing work for later; never store the packet itself, yield, or pass it to task.spawn.

Callback return values are ignored; returning false does not block. Callback errors are caught and written to native debugger output. A callback can call packet:SetData(packet.AsString) to keep an unchanged copied payload. packet:Block() blocks immediately; no return value is needed.

## Send enums

Priority: 0 Immediate, 1 High, 2 Medium (default), 3 Low.

Reliability: 0 Unreliable, 1 UnreliableSequenced, 2 Reliable, 3 ReliableOrdered (default), 4 ReliableSequenced, 5 UnreliableWithAckReceipt, 6 ReliableWithAckReceipt, 7 ReliableOrderedWithAckReceipt. Ordering channel: 0 through 31, default 0.

Payload tables are read as an array. Numbers are converted to lua_Integer before the 0..255 check; pass integer bytes to avoid truncation. raknet.send runs registered callbacks and has no native send-result return.
`,
drawing: `
## Common properties

| Property | Type | Default / behavior |
| --- | --- | --- |
| Visible | boolean | false |
| Transparency | number | 1; opacity, 1 is fully visible and 0 invisible |
| Color | Color3 | White |
| ZIndex | number | 0; rendering order |
| Thickness | number | 1 |
| Class / ClassName | string | Read-only class name |
| __OBJECT_EXISTS | boolean | Read-only lifetime flag |
| Remove / Destroy | object:Remove(): () | Same removal operation |

Drawing objects are screen-space userdata. Positions use Vector2 pixels; colors use Color3 components. Unknown property reads return nil and unknown/read-only writes do nothing. Visible must be set true. Renderer/font/image backend readiness affects whether an object appears.

## Properties by class

| Class | Additional properties and defaults |
| --- | --- |
| Line | From: Vector2=(0,0), To: Vector2=(0,0) |
| Text | Text: string="", Size: number=13, Position: Vector2=(0,0), Center: boolean=false, Outline: boolean=false, OutlineColor: Color3=black, Font: number=0, TextBounds: Vector2 (read-only, computed) |
| Circle | Position: Vector2=(0,0), Radius: number=0, NumSides: number=24 (clamped 3..128), Filled: boolean=false |
| Square | Position: Vector2=(0,0), Size: Vector2=(0,0), Filled: boolean=false |
| Triangle | PointA, PointB, PointC: Vector2=(0,0); Filled: boolean=false |
| Quad | PointA, PointB, PointC, PointD: Vector2=(0,0); Filled: boolean=false |
| Image | Position, Size: Vector2=(0,0); Data: binary string=""; Uri/Url: string=""; Rounding: number=0; Rotation: number=0 |

Fonts are Drawing.Fonts.UI=0, System=1, Plex=2, Monospace=3. Text.Font is clamped to 0..3. Image.Data stores encoded image bytes for backend upload; Uri/Url uses the configured fetching backend. Neither is a Roblox ImageLabel.Image property. Image.Rotation is measured in degrees around the image center. A finite nonzero rotation uses a rotated quad; otherwise positive Rounding applies rounded corners in renderer-scaled pixels. Rotation takes precedence over Rounding when both are set.

Use object:Remove() or object:Destroy() to release each owned object. Removed userdata can still pass isrenderobj; __OBJECT_EXISTS becomes false. cleardrawcache clears everyone's drawings.
`,
console: `
## Stub behavior

Each console action has an individual reference page, with its compatibility spellings listed as aliases. Creation, destruction, printing, clearing, title, visibility, and info functions return no values. Input, warning, and error functions return an empty string. rconsoleinput does not wait for input. print and warn write to Roblox's Developer Console (F9); script errors also appear in Byte's Output.
`,
};
