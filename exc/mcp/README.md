# Byte MCP

MCP server that gives AI apps live access to Roblox through Byte. Ships to users
as `byte-mcp.exe` (Node single executable) on the CDN key `mcp`; the launcher's
AI Connect page downloads it into `%LOCALAPPDATA%\ByteInternal\mcp\`.

- In-game tools write Luau into Byte's script channel
  (`ByteInternal\Com\<pid>\txt.txt`) and read the reply that the wrapper
  `writefile`s into `Workspace\byte-mcp\res\<id>.json`. No module changes.
- `byte-mcp setup` writes MCP config for every AI app it finds
  (src/setup.ts). JSONC files are edited in place so comments survive.
- `byte-mcp http --port 8735` serves Streamable HTTP on 127.0.0.1 with a bearer
  token from `ByteInternal\mcp-token.txt`.

## Build

```
npm ci
npx tsc                  # dev build: node build/index.js
node scripts/pack.mjs    # dist/mcp/byte-mcp.exe + node_modules/koffi
```

Release: zip the contents of `dist/mcp` (flat, `byte-mcp.exe` at the root),
publish it as CDN key `mcp`, then set `mcp_version` and `mcp_sha256` in
byte-api-update. Bump `VERSION` in src/index.ts for every release so the
launcher offers the update.
