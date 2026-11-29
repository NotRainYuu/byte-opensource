; Direct syscalls. Bypass ntdll's user-mode Nt* stubs so Byfron / Hyperion
; hooks on those exports never see our reads or writes.
;
; SSNs are loaded from globals defined in memory.cpp and populated at startup
; by Luck_InitSyscalls() (Hell's Gate / Halo's Gate walk of ntdll). Hardcoding
; SSNs used to work but shifted between Windows builds — Win11 26200 vs 22635
; vs older 22H2 — and a wrong SSN silently returns the wrong NTSTATUS and blows
; up somewhere far downstream. Dynamic resolution ends that whole class of bug.

EXTERN g_ssnRead:DWORD
EXTERN g_ssnWrite:DWORD

.code

Luck_ReadVirtualMemory PROC
    mov r10, rcx
    mov eax, DWORD PTR [g_ssnRead]
    syscall
    ret
Luck_ReadVirtualMemory ENDP

Luck_WriteVirtualMemory PROC
    mov r10, rcx
    mov eax, DWORD PTR [g_ssnWrite]
    syscall
    ret
Luck_WriteVirtualMemory ENDP

END
