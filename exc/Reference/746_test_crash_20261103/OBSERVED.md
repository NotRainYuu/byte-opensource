# 746 inject test — observed crash

**Date:** 2026-11-03
**Config:** `BYTE_SUPPORTED_HASH=version-4dcf516fd7214b1c` env override on Byte launcher
**Target:** Roblox 0.746.0.7461264 (version-4dcf516fd7214b1c)
**Module.dll:** build-746 release, sha256 `B0FC28F9D9158BF0E849BE99A3990E805D4C5C7F99B93BDA7692D77E429F9C81`
  - 7 vmval encoding macros flipped (Encryptions.hpp)
  - TString/LuaTable/Closure/CallInfo/stringtable/Proto/lua_State all rewritten to 746 offsets (lobject.h, lstate.h)
  - lua_State.finalizers/size_ci as a union at 0x80 (746 field_0x80 slot)
  - Oth.hpp:1060 size_ci check removed
  - **global_State left at 745 layout** — the known gap

## Timeline (local)

- 21:42:25  Byte console: `Launching Roblox version-4dcf516fd7214b1c`
- 21:42:27  Roblox 746 process started
- ...       Login UI → `userDidLogin` → scene bind → HTTP calls
- 21:42:45  Byte console: `Injected into Roblox.`
- 21:42:46  Byte console: `Detached from PID 30824.` + Crashpad fires
- Total pre-inject: 18s. Post-inject: **~1s to crash.**

## Attributes

```text
AppVersion=0.746.0.7461264
BuildVariant=Win64
EngineVersion=0.746.0.7461264
```

## Interpretation

Crash fires within ~1 second of Module.dll loading. That's the signature of a
`global_State` member accessed at the wrong offset — hot paths that touch
`global->cb.interrupt`, `global->cb.useratom`, `global->udatadirect`,
`global->lightuserdataname`, `global->mt`, `global->tmname` on every script
step. None of those fields got relocated in Module.dll because
`Dependencies/Luau/VM/src/lstate.h`'s `global_State` definition is still the
745 layout.

Needed next: live-attach via `tools/byteport/` against a running 746 Roblox
BEFORE Byte injects, dump the global_State region, and anchor each field to
its 746 offset. The Credoxy 746 static dump only labeled ~15 of the ~40 named
fields; the rest need live confirmation.

## Files staged here

- `crashhandler.log`  — Crashpad handler output
- `player.log`         — Roblox player log (last activity before crash)
- `minidump.dmp`       — Crash minidump (if staged — load in WinDbg for the fault address + stack)
