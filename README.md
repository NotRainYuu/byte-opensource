# Byte (open source archive)

> [!WARNING]
> **Outdated and detected.** This is an archive of the old Byte source. It will not work against current Roblox builds. Use it as a reference only.

This repository contains the full source of Byte at the time it was archived: the internal executor, the external, and the website. It is meant as a reference for anyone building their own executor or learning how the pieces fit together.

## Contents

| Folder | What is inside |
| :--- | :--- |
| `exc/` | The executor: C++ core, Roblox environment and Luau integration, WebView2 UI (`ByteUI`, `ui`), installer, MCP server (`mcp`), developer tools (`tools`) and third-party dependencies |
| `ext/` | The external: `byte-external` (overlay and features), `byte-ext-build` (launcher and installer) and example Roblox scripts |
| `web/` | The website: Vite + React 19 site, account area, API workers and the executor environment docs (`env-docs`) |

Each part has its own README with build notes where available (for example [`web/README.md`](web/README.md) and [`exc/mcp/README.md`](exc/mcp/README.md)).

## Notes

- No support is provided and issues will not be answered.
- Third-party code under `exc/Dependencies` keeps its own license.
- Using executors in Roblox breaks the Roblox Terms of Use and can get accounts banned.
