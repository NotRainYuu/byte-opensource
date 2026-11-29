# 745 -> 746 port delta (version-5a21b87bbc2641cf -> version-4dcf516fd7214b1c)

Source: Credoxy 2.6.6 dump of `0.746.0.7461264_decrypted.exe` on 2026-11-03.
Reference files landed in `Reference/`:
- `746structs.txt` — full struct dump, annotated with every 745→746 shift
- `746offsets.hpp` — raw Credoxy offsets header (unmodified from the dump)
- `745structs.txt.bak-<ts>` — the prior reference, kept for diffing

Live editable copy in-tree: `Roblox/Update/Offsets.hpp` (addresses swapped,
flagged UNVERIFIED where the 746 dump did not cover the symbol).

---

## 1. vmval encoding macros — SEVEN FLIPPED

The VM-value encoding tag for each pointer slot changed on seven slots.
Every memory access that reads/writes through these macros **must** rebuild
with the new tag or it will read the wrong register and crash on first touch.

| macro                   | 745     | 746     |
|-------------------------|---------|---------|
| CLOSURE_CONT_ENC        | vmval3  | **vmval4** |
| LSTATE_STACKSIZE_ENC    | vmval2  | **vmval1** |
| PROTO_DEBUGINSN_ENC     | vmval3  | **vmval4** |
| PROTO_DEBUGNAME_ENC     | vmval3  | **vmval4** |
| PROTO_LOCVARS_ENC       | vmval3  | **vmval2** |
| PROTO_TYPEINFO_ENC      | vmval2  | **vmval4** |
| PROTO_USERDATA_ENC      | vmval1  | **vmval3** |

Unchanged: PROTO_ABSLINEINFO (vmval4), PROTO_LINEINFO (vmval3),
PROTO_SOURCE (vmval1), PROTO_UPVALUES (vmval4), TSTRING_HASH (vmval2),
UDATA_META (vmval2).

---

## 2. Struct layout — fields reshuffled, not just offsets

### `Proto` — size 0xE8 → 0xF0 (+8 bytes)

| field           | 745 offset | 746 offset |
|-----------------|-----------:|-----------:|
| nups            | 0x3        | **0x5**    |
| numparams       | 0x4        | **0x7**    |
| flags           | 0x5        | **0x6**    |
| is_vararg       | 0x6        | **0x3**    |
| maxstacksize    | 0x7        | **0x4**    |
| lineinfo        | 0x8        | **0x40**   |
| upvalues        | 0x10       | **0x20**   |
| codeentry       | 0x18       | **0x90**   |
| debugname       | 0x20       | *(removed — folded into union with source?)* |
| gclist          | 0x28       | **0x38**   |
| source          | 0x30       | **0x58**   |
| typeinfo        | 0x40       | **0x30**   |
| execdata        | 0x48       | **0x8**    |
| exectarget      | 0x50       | **0x10**   |
| p               | 0x58       | **0x50**   |
| locvars         | 0x60       | **0x78**   |
| userdata        | 0x70       | **0x80**   |
| abslineinfo     | 0x78       | **0x70**   |
| k               | 0x80       | **0x60**   |
| code            | 0x88       | **0x68**   |
| debuginsn       | 0x90       | **0x48**   |
| sizeupvalues    | 0x98       | **0xA0**   |
| sizelocvars     | 0xA0       | **0x9C**   |
| sizecode        | 0xB8       | **0xA8**   |
| sizek           | 0xB0       | **0xAC**   |
| sizelineinfo    | 0xBC       | **0xB0**   |
| sizetypeinfo    | 0xB4       | **0xB8**   |
| linegaplog2     | 0xA8       | **0xBC**   |
| feedbackvec     | 0xC0       | 0xC0 (same)|
| feedbackvecsize | 0xC8       | 0xC8 (same)|
| funid           | 0xCC       | 0xCC (same)|
| optimized       | 0xD0       | 0xD0 (same)|
| cost            | 0xF0 (745 had hole) | **0xE0** |

### `lua_State` — size 0x88 (same) — fields relocated

| field          | 745    | 746     |
|----------------|-------:|--------:|
| status         | 0x3    | 0x3 (same) |
| singlestep     | 0x5    | **0x4** |
| isactive       | 0x6    | **0x5** |
| activememcat   | 0x4    | **0x6** |
| userdata       | 0x20   | **0x8** |
| gt             | 0x80   | **0x10**|
| namecall       | 0x68   | **0x18**|
| end_ci         | 0x10   | **0x20**|
| base_ci        | 0x18   | **0x28**|
| openupval      | 0x78   | **0x30**|
| nCcalls        | 0x8    | **0x38**|
| baseCcalls     | 0xA    | **0x3A**|
| cachedslot     | 0xC    | **0x3C**|
| gclist         | 0x28   | **0x40**|
| stack          | 0x40   | 0x48    |
| global         | 0x38   | **0x50**|
| base           | 0x50   | **0x58**|
| top            | 0x48   | **0x60**|
| stack_last     | 0x58   | **0x68**|
| ci             | 0x30   | **0x70**|
| stacksize      | 0x70   | **0x78**|

### `global_State` — field order rewritten; whole layout shifted

Full table in `746structs.txt`. Load-bearing moves:

| field          | 745    | 746    |
|----------------|-------:|-------:|
| currentwhite   | 0x38   | **0x0** |
| gcstate        | 0x39   | **0x2** |
| frealloc       | 0x28   | **0x8** |
| ud             | 0x30   | **0x10**|
| gcstepsize     | 0x40   | **0x18**|
| gcstepmul      | 0x44   | **0x1C**|
| gcgoal         | 0x3C   | **0x20**|
| gray           | 0x10   | **0x28**|
| grayagain      | 0x20   | **0x30**|
| weak           | 0x18   | **0x38**|
| strt           | 0x0    | **0x44**|
| GCthreshold    | 0x48   | **0x60**|
| totalbytes     | 0x50   | **0x68**|
| mainthread     | 0x70   | **0x78**|
| uvhead         | 0x78   | **0x80**|
| freepages      | 0xA0   | **0xB0**|
| freegcopages   | 0x1E0  | **0x1F0**|
| mt             | 0x438  | **0x338**|
| ttname         | 0x3C8  | **0x3A8**|
| tmname         | 0x320  | **0x418**|
| pseudotemp     | 0x608  | **0x620**|
| registry       | 0x618  | **0x630**|
| rngstate       | 0x638  | **0x6E0**|
| ecb            | 0x6D0  | **0x6E8**|
| udatadirect    | 0x930  | **0x940**|
| **allgcopages**| **0x58** | **0x35A0** (jumped 0x3548 bytes) |
| sweepgcopage   | 0x68   | **0x35A8**|
| memcatbytes    | 0x3848 | **0x3858**|
| udatagc        | 0x4048 | **0x4058**|
| udatamark      | 0x4448 | **0x4458**|
| udatamt        | 0x4848 | **0x4858**|
| weakregistry   | 0x4C48 | **0x4C58**|
| builtinPcall   | 0x5478 | **0x5488**|
| builtinXpcall  | 0x5480 | **0x5490**|
| gcstats        | 0x54D0 | **0x54E0**|
| gcmetrics      | 0x5590 | **0x55A0**|

The `allgcopages` jump is the one to triple-check — any GC-walker in Byte's
module that read it at 0x58 (745) now reads garbage in the Shared/strt
region. This almost certainly manifests as a crash the first time GC
sweeps.

### `CallInfo` — fully reshuffled

| field    | 745    | 746    |
|----------|-------:|-------:|
| base     | 0x10   | **0x0**  |
| top      | 0x18   | **0x8**  |
| func     | 0x8    | **0x10** |
| p        | 0x0    | **0x18** |
| savedpc  | 0x20   | 0x20 (same) |
| nresults | 0x28   | 0x28 (same) |
| flags    | 0x2C   | 0x2C (same) |

### `Closure` — union order swapped

| field          | 745    | 746     |
|----------------|-------:|--------:|
| isC            | 0x3    | **0x5** |
| nupvalues      | 0x4    | 0x4 (same) |
| preload        | 0x5    | **0x3** |
| stacksize      | 0x6    | 0x6 (same) |
| c.debugname    | 0x10 (inside union) | **0x18** |
| c.cont         | 0x8 (inside union)  | **0x20** |
| c.f            | 0x0 (inside union)  | **0x28** |
| c.upvals[]     | 0x18 (inside union) | **0x30** |

### `LuaTable` — header byte order swapped

| field       | 745 | 746 |
|-------------|----:|----:|
| tmcache     | 0x3 | 0x3 (same) |
| safeenv     | 0x6 | **0x4** |
| nodemask8   | 0x7 | **0x5** |
| readonly    | 0x5 | **0x6** |
| lsizenode   | 0x4 | **0x7** |

### `TString` — atomflag split

745: `atomflag uint16 @ 0x4`
746: `marker int16 @ 0x4` + `atom int16 @ 0x6` (explicit split)

### `stringtable` — hash moved

| field | 745 | 746 |
|-------|----:|----:|
| hash  | 0x0 | **0xC** |
| nuse  | 0x8 | **0x0** |
| size  | 0xC | **0x4** |

### `LuaNode` — val/key swap

745: `key @ 0x0, val @ 0x10`
746: `val @ 0x0, key @ 0x10`

### `RobloxExtraSpace` — identity/script layout shifted

| field                 | 745    | 746    |
|-----------------------|-------:|-------:|
| scriptContext         | 0x70   | *(gone — see identity)* |
| identity (type/asset) | 0x60/0x68 | **identityFlags 0x68 / identity 0x70** |
| scriptContextMetadata | *(new)* | **0x78** |
| capabilities          | 0x80   | *(gone — look up via Capabilities::Capabilities offset path)* |
| script                | 0x88   | **0x50** |
| targetInstance        | *(new)* | **0x98** |
| isThreadTerminated    | *(new)* | **0xA8** |
| isYielded             | *(new)* | **0xA9** |
| flags[2]              | *(new)* | **0xAA** |
| threadFlags           | *(new)* | **0xAC** |
| customThreadData      | *(new)* | **0xB0** |

---

## 3. Namespace::Offsets.hpp address updates (all applied)

Fully updated in `Roblox/Update/Offsets.hpp`. One-line summary:

| group                 | old base | new base |
|-----------------------|---------:|---------:|
| Print                 | 0x1C50690 | 0x1CA9A30 |
| OpcodeLookupTable     | 0x71CFBA0 | 0x735B280 |
| Luau::LuaO_NilObject  | 0x6735848 | 0x68BA8E8 |
| Luau::LuaH_DummyNode  | 0x67352E8 | 0x68B9F58 |
| Luau::LuaD_Throw      | 0x25F6560 | 0x26360E0 |
| Luau::Luau_Execute    | 0x26228C0 | 0x26789E0 |
| Luau::LuaVM_Load      | 0x41C70F0 | 0x426A570 |
| ExtraSpace::ScriptContextResume   | 0x4270490 | 0x431B1F0 |
| ExtraSpace::ScriptContextToResume | 0xA50     | 0xA28     |
| Identity::Identity    | 0x83B6678 | 0x855CF68 |
| Capabilities::GetCapabilities | 0x1C905D0 | 0x1CEA140 |
| InstanceBridge::Push  | 0x41B76C0 | 0x42594C0 |
| TaskSchedulerPtr      | 0x8C9D698 | 0x8E4D7B8 |
| ScriptContext::RequireBypass | 0xB50 | 0xB71 |
| DataModel::GameLoaded | 0x588     | 0x5C8     |
| DataModel::FakeDataModelToDataModel | 0x1F8 | 0x1F0 |
| DataModel::FakeDataModelPointer | 0x8D06600 | 0x8EB6960 |
| Touch::FireLeftMouseClick  | 0x3C00500 | 0x3C6DAF0 |
| Touch::FireRightMouseClick | 0x3C006A0 | 0x3C6DC90 |
| Touch::FireMouseHoverEnter | 0x3C01A70 | 0x3C6F060 |
| Touch::FireMouseHoverLeave | 0x3C01C10 | 0x3C6F200 |
| Touch::FireProximityPrompt | 0x30A8980 | 0x30FD840 |
| Touch::FireTouchInterest   | 0x1498FE0 | 0x14B6AE0 |
| Signal::CastArgs          | 0x4134690 | 0x41CB820 |
| Signal::DisconnectConnect | 0x419A260 | 0x4239210 |
| RobloxProperty::GetProperty | 0x1C8E7F0 | 0x1CE8360 |
| RobloxProperty::GetPropertyData | *(new)* | 0x1CEBC50 |
| RobloxProperty::KTable    | 0x838A130 | 0x8530CF0 |
| GetFFlag                  | 0x4A38860 | 0x4B12B50 |
| SetFFlag                  | 0x4A37D60 | 0x4B12050 |
| FLogDataBank              | 0x83EBA48 | 0x858F8E8 |

---

## 4. UNVERIFIED symbols (not in 746 dump) — must re-prove before use

Code paths that touch these will JUMP TO GARBADDR / READ WRONG MEMBER until
a live dump proves the 746 value. All are flagged `// 746: UNVERIFIED` in
`Offsets.hpp`.

- ScriptVm::VTables[3]
- DataModel::Primitive, DataModel::Overlap
- Scripts::ServerContextFlag
- Instance::Parent
- TaskScheduler::JobTypeName (0xF8), ScriptContextSlot
- Renderer::VisualEngine, VisualEngineToRenderView
- RenderView::RenderJobToView, ViewToDevice, DeviceToSwapChain
- RobloxProperty::PropertyMapOffset (and MemberMap::Ctrl/Entries/Mask/Shift)
- Property::* (Name/ReadCapabilities/StatIndex/TypeInfo/Flags/GetSet)
- TypeInfo::TypeNum
- SharedString::rbx_operator_delete
- ReflectionRuntime::string_result_destroy
- Raknet::* (RakPeer/RakPeerLegacy/UseRbxTransportClient/
  RobloxOperatorNew/NetworkStreamCtor/NetworkStreamRefCountVft)

Re-dump with `tools/byteport/` live-attach + hot-RIP sampling against a
running 746 client, or add targeted sigscans in the dumper.

---

## 5. Blockers before Byte 1.0.24 ship

1. All seven `vmval*` encoding macro flips must land in whichever header
   wraps them in Byte's Luau fork (likely `Dependencies/Luau/VM/src/`).
2. `Proto`, `lua_State`, `global_State`, `Closure`, `CallInfo`, `LuaTable`,
   `TString`, `stringtable`, `LuaNode` members referenced by raw offset must
   switch to the 746 offsets listed above.
3. `allgcopages` moved 0x3548 bytes — any GC-walker written against 0x58
   needs updating; it is the most likely crash source on first boot.
4. All UNVERIFIED symbols above need a byteport re-dump pass.
5. Byte's bytecode version is still 6 per prior 745 port notes — confirm
   on 746 before shipping (Credoxy dump does not list the VM bytecode
   version; read it from Luau's `LBC_VERSION_TARGET` symbol or compare
   script header bytes against a signed 746 script).

---

## 6. byteport verify results (2026-11-03)

Ran `python byteport.py verify 0.746.0.7461264_decrypted.exe --hpp Roblox/Update/Offsets.hpp`:

- **OK: 31** — every 746 address lands on a real function start or data
  slot. Includes the full Luau trio (LuaD_Throw, Luau_Execute, LuaVM_Load),
  all six Touch:: Fire* functions, Signal::CastArgs + DisconnectConnect,
  RobloxProperty::GetProperty + KTable + the new GetPropertyData,
  InstanceBridge::Push, ExtraSpace::ScriptContextResume, GetFFlag/SetFFlag,
  TaskSchedulerPtr, DataModel::FakeDataModelPointer, Identity::Identity +
  GetIdentityStruct, Capabilities::GetCapabilities, Raknet::UseRbxTransportClient
  and Raknet::NetworkStreamCtor.
- **SUSPECT: 4** — addresses are reachable in the 746 binary but byteport
  can't prove they're the right functions. Need live attach / live hex-dump
  to confirm, or a re-anchor pass:
    - `SharedString::rbx_operator_delete` @ 0x4A21BD0 (0 callers, not on
      func_starts; prologue `mov eax, ecx / shr eax, 1 / and eax, 1`)
    - `ReflectionRuntime::string_result_destroy` @ 0x7506D0 (0 callers;
      prologue `or eax, 0x6ad1b33 / mov edx, 0xb / lea rcx, [rbp - 0x50]`)
    - `Raknet::RobloxOperatorNew` @ 0x4A037D0 (0 callers, not on func_starts;
      prologue `mov rcx, [rbx+8] / cmp r15, rdx / je 0x4a037ec`)
    - `Raknet::NetworkStreamRefCountVft` @ 0x6FC3AC0 (slot0=0x768120 looks
      right but no RTTI anchor)
- **BAD: 0**

Still unverified (not covered by `verify`): ScriptVm::VTables[3]. Needs
live-attach + sigscan.

## 7. File map (what landed where)

```
Reference/
  746structs.txt                             (new, annotated with 745->746 shifts)
  746offsets.hpp                             (new, raw Credoxy dump)
  746_PORT_DELTA.md                          (new, this doc)
  746_RobloxPlayerBeta_decrypted.bin         (new, 18 MB decrypted PE image)
  746_heap.bin                               (new, 1.5 MB companion heap dump)
  746_imports.txt                            (new, RVA -> dll!fn import list)
  746_RobloxPlayerBeta_README.txt            (new, notes on the above three)
  745structs.txt.bak-<ts>                    (new, auto-backup)

Roblox/Update/
  Offsets.hpp                                (updated to 746 addresses + UNVERIFIED flags)
  Offsets.hpp.pre-746-<ts>.bak               (new, auto-backup of 745 version)
```
