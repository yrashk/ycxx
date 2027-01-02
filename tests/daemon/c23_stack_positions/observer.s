// Original Apple arm64 Mach-O test code, #5033. No compiler output used.
// Typed caller -> leaf. w0 byte displacement, w1 sentinel family.
// Bounds are the last permissible 4-byte word starts, not rounded stack sizes.
.text
.p2align 2
.globl _scan8
_scan8:
    cmp w0, #20
    b.hi Lbad
    b Lscan
.globl _scan9
_scan9:
    cmp w0, #24
    b.hi Lbad
    b Lscan
.globl _extended8
.globl _extended9
_extended8:
_extended9:
    cmp w0, #52
    b.hi Lbad
Lscan:
    tst w0, #3
    b.ne Lbad
    ldr w9, [sp, w0, uxtw]
    sub w9, w9, w1
    sub w10, w9, #1
    cmp w10, #6
    csel w0, w9, wzr, ls
    ret
Lbad:
    mov w0, #255
    ret

// Assembly caller -> typed callee. Preserve the incoming pick in w0.
// Frame record is outside the initialized 64-byte outgoing area.
.globl _from8
_from8:
    mov w12, #8
    b Lsetup
.globl _from9
_from9:
    mov w12, #9
Lsetup:
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    sub sp, sp, #64
    mov w9, #0
Lfill:
    add w10, w9, #64
    str w10, [sp, w9, uxtw]
    add w9, w9, #4
    cmp w9, #64
    b.lo Lfill
    mov w1, #2
    mov w2, #3
    mov w3, #4
    mov w4, #5
    mov w5, #6
    mov w6, #7
    mov w7, #8
    cmp w12, #9
    b.eq Lnine
    bl _receive8
    b Ldone
Lnine:
    bl _receive9
Ldone:
    add sp, sp, #64
    ldp x29, x30, [sp], #16
    ret
