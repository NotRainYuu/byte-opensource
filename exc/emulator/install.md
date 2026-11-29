# byte-emu — hyperion emulator for byte executor

Pinned to Roblox `version-7a0c6d10fcb34a2c` (build `0.743.0.7431129`).
Handles all 18 service trap sites; no 5000 ms Module.dll delay; new ARX challenge
derivation, per-site salted callback vector, dual-clock timing window, scrubbed
notice block.

## Build

Open `byte-emu.sln` in Visual Studio 2022 (any 17.x) and build `Release|x64`,
or from a VS Developer command prompt:

```
msbuild byte-emu.sln /p:Configuration=Release /p:Platform=x64 /m
```

Output: `build/RobloxPlayerBeta.dll`.

Toolset is `v143` (standard VS2022). The LZMA C sources under `third_party/lzma`
build with warnings off; the C++ sources build clean under `/W4 /WX /guard:cf
/std:c++latest /permissive-`.

## Deploy

1. Copy `RobloxPlayerBeta.dll` next to the real Roblox client folder
   (same directory as the original `RobloxPlayerBeta.exe`).
2. Drop your `Module.dll` into the same directory. It is picked up as soon as
   the file exists — no fixed delay. If the file is missing the loader polls at
   25 ms for up to 2.5 s, then gives up quietly.
3. Launch Roblox. The DLL arms the entry, restores the host image, wires 18
   service handlers, patches the five code sites, and hands control back to
   the restored entrypoint.

## What ships inside

- `src/windows/services.cpp` — 18-entry function-pointer dispatch table, one
  specialised handler per trap site, lock-free callback trampoline page with
  CFG registration, per-call site salt from SplitMix(origin, QPC, seed).
- `src/windows/runtime.cpp` — immediate Module.dll load with 2.5 s retry
  window, no `WaitForSingleObject(5000)` gate.
- `include/byte_emu/profiles/update.hpp` — profile for
  `version-7a0c6d10fcb34a2c`; `image_size = 0x931f000`, 18 verified trap RVAs,
  `protected_services_verified = true`.
- `include/byte_emu/dispatch.hpp` — 18-variant `Service` enum
  (`callbacks_1..6`, `acknowledge_1..7`, `timing_1`, `notice_1`,
  `challenge_1`, `records_1..2`) + `ServiceFamily` roll-up.
- `src/core/protocol.cpp` — legacy challenge body generator kept for ABI; the
  live challenge path uses a 4-round, 32-word ARX permutation in
  `services.cpp`.
- `resources/payload.7z` — restoration image (`.text` + unwind table) for the
  pinned build; fingerprint stays
  `094d3590ccaa599f15c0823bf44888f704f6c8db3f6e9b887ec584471ef4923f`.

## Updating to a newer Roblox build

1. Decrypt the new `RobloxPlayerBeta.exe`.
2. Run the scanner at
   `scratchpad/scan.mjs` (bundled with the rebuild) to list current trap RVAs,
   image size, and edit-site bytes.
3. Re-pin values in `include/byte_emu/profiles/update.hpp`
   (`image_size`, `original_entry`, `restored_entry`, text/unwind/mux/proxy/png/
   lua/tray/identity RVAs, `rules{}`).
4. If the restored `.text` or unwind table changed, rebuild `payload.7z` and
   update `payload_sha256`.
5. Rebuild. No other file changes.
