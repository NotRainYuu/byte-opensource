# ByteDumper

Standalone offset / struct / encryption dumper for the Roblox client — written
for the Byte executor pipeline. One `.exe`, WebView2 UI, no runtime deps.

## What it does

1. Enumerates installed Roblox versions under
   `%LOCALAPPDATA%\Roblox\Versions\version-*`.
2. Takes a version hash from the UI (or auto-picks the newest).
3. Launches `RobloxPlayerBeta.exe` from that folder with the loader-skip args,
   waits for Hyperion to finish decrypting the main image in-memory.
4. Snapshots `.text` + `.rdata` out of the live process via
   `ReadProcessMemory` into a flat image buffer.
5. Pattern-scans the snapshot against a built-in sig DB
   (`src/sigs.hpp`), resolves `lea rip+disp32` / `call rel32` /
   `mov reg,[reg+disp]` sites with the mini x64 reader in
   `src/resolver.hpp`.
6. Walks the live process for the dynamic encryption state
   (`k_table` dump, FFlag xor map, heap-tag harvester).
7. Writes four result files:
   - `results/<hash>/internal.hpp` — RVAs used from inside the module.
   - `results/<hash>/external.hpp` — `ReadProcessMemory` chains.
   - `results/<hash>/structs.json`  — class/field layout map.
   - `results/<hash>/encs.hpp`     — ktable + fflag xor + heap tags.
8. Streams the full log to the UI as it runs.

## Build

```powershell
cmake -S . -B build -A x64 ^
  -DWEBVIEW2_DIR="C:/Users/user/Downloads/byte executor/Dependencies/WebView2"
cmake --build build --config Release
```

Output: `bin/ByteDumper.exe`.

## Running

Launch `ByteDumper.exe`. The UI opens on the Dump tab. Paste a version hash
(e.g. `version-7a0c6d10fcb34a2c`) or hit "Latest" to auto-pick. Press **Run**.

The log pane streams each stage; the four result tabs populate as the
corresponding stage finishes.

## Layout

```
tools/ByteDumper/
  CMakeLists.txt
  README.md
  generate_ui_header.py        bundles ui/ into a C++ header at build time
  src/
    main.cpp                   WinMain + host bootstrap
    host.hpp                   WebView2 window, IPC bridge, log sink
    dumper.hpp                 orchestrator state machine
    process.hpp                versions discovery, launch, module snapshot
    scanner.hpp                PE parse + pattern scan primitives
    resolver.hpp               x64 lea/mov/call resolver
    sigs.hpp                   pattern DB (internal + external)
    encs.hpp                   dynamic encryption state harvester
    output.hpp                 result writers (hpp + json)
  ui/
    index.html
    styles.css
    app.js
```

## Notes

- The dumper runs the Roblox client only long enough to grab the decrypted
  image — kill-signal is sent as soon as the snapshot + encs pass are done.
- Everything is written per-hash so previous dumps are kept side-by-side for
  diffing between client versions.
- The sig DB is a plain `constexpr` array in `src/sigs.hpp`. New sigs go
  there, rebuild, done.
