746 RobloxPlayerBeta.dll decrypted reference
=============================================
Source: C:\Users\user\Downloads\dump.7z (user-supplied, 2026-11-03)
Target client: Roblox 0.746.0.7461264 (version-4dcf516fd7214b1c)

Files
-----
746_RobloxPlayerBeta_decrypted.bin   18,025,984 bytes
    MZ header starts with 4D 5A 78 00 (non-standard — the "x\0" after MZ is
    a decrypt-dumper marker, not stock Microsoft linker output).
    Likely dump of the post-Hyperion-unwrap stock RobloxPlayerBeta.dll image.
    Contains Standard imports: kernel32, ntdll, kernelbase, advapi32.
    Byte-specific markers (Hyperion / Module.dll / byte-executor): NONE.
    => This is a reference image to re-anchor Byte's emu RobloxPlayerBeta.dll
       patches onto; NOT a drop-in replacement.

746_heap.bin                          1,564,672 bytes
    Companion heap-dump captured during the decrypt run. Useful for
    recovering runtime-initialized tables (string pool, vftables with lazy
    population) that the static dump leaves zeroed.

746_imports.txt                       3,318 bytes
    Flat import list: RVA -> dll!function. Fast lookup for finding where the
    client calls into kernel32/ntdll — useful for anti-anti-debug paths and
    for picking out TLS/thread-local hooks.

Workflow for the dev
--------------------
1. Diff this against Byte's current RobloxPlayerBeta.dll emu source
   (last compiled against the 745 stock image) to find the deltas that need
   re-anchoring on 746.
2. Confirm bytecode-table RVAs line up with Credoxy's 746 dump
   (0.746.0.7461264_decrypted.exe) and the updated Reference/746offsets.hpp.
3. Rebuild the emu with the 746 anchor points + the vmval encoding macro
   flips called out in 746_PORT_DELTA.md.
4. Hand the rebuilt plain RobloxPlayerBeta.dll back to the pack machine for
   Themida v2 wrap + CDN stage.
