# Linux x86-64 hosted executables

[#390](https://github.com/yrashk/ycxx/issues/390) slice 3 and 4: `ycxx cxx main.cpp -o main`
on x86-64 Linux links a dynamically linked executable that the target loader and glibc start,
with libycxx's GCC-built runtime, as `ycxx` does on arm64 macOS (#842).
The freestanding paths keep their own linker (`-nostdlib`, [linux-dynamic-executable.md](linux-dynamic-executable.md)).

## Driver

Without `-nostdlib`, a Linux executable link is hosted. The runtime is configured when ycxx is
built on an x86-64 Linux host. The compiler that builds ycxx supplies these paths through
`-print-file-name`. The link order is:

1. `crt1.o`, `crti.o`
2. the operands in command-line order: sources, objects, archives, then shared objects
3. libycxx's `libycxx.a` and `libycxx-abi.a`, unless `-nostdlib++`
4. `libm.so`, `libgcc_eh.a`, `libgcc.a`, `libc.so`
5. `crtn.o`

The interpreter is the psABI's `/lib64/ld-linux-x86-64.so.2`. It is the `YCXXC_LINUX_LOADER`
cache variable. libycxx's `ycxx-link-options` supplies `-u` names and
`--export-dynamic-symbol` names. A ycxx built elsewhere reports that hosted Linux linking needs a
ycxx built on x86-64 Linux.

glibc installs `libc.so` and `libm.so` as GNU linker scripts. The driver expands `GROUP`,
`INPUT` and `AS_NEEDED` lists of absolute paths at ingress, and ignores `OUTPUT_FORMAT`. Any
other script command is an error. Every file is snapshotted then. Configured runtime files
share snapshots while their size and modification time are unchanged, as the Darwin runtime
archives do. ycxx's own objects reach the linker as relocatable ELF from the object writer.

## Symbol resolution

Inputs are processed in order. Object definitions follow the gABI rules: a strong definition
replaces a weak one, and two strong definitions are an error. A common symbol yields to a
definition. The first COMDAT group with a signature is kept. A later copy's sections are
dropped, and its symbols defined there neither define nor reference.

An archive member is fetched when a nonweak reference to one of its indexed names is
outstanding. Each archive's index stays available for the rest of the link. A later reference
can still fetch from an earlier archive, as in a whole-link group. `libc_nonshared.a`, listed
after `libc.so.6`, therefore resolves names that `libc.so.6` only exports as hidden
compatibility versions, such as `atexit`.

A shared object defines a name only when no object or archive has defined it. A weakly
referenced name that only an unfetched archive member indexes counts as undefined. A shared
object takes each name's default version and skips hidden (nondefault) versions (LSB "Symbol
Versioning"). Its own `DT_NEEDED` entries are left to the loader. A non-`AS_NEEDED` shared
input is always `DT_NEEDED`. An `AS_NEEDED` input is `DT_NEEDED` only when it resolves a
reference.

The executable exports a default-visible definition that a shared input also exports. The
library's own references then bind to it, as when a program supplies `malloc`.

A shared input's undefined dynamic symbols are references too, as GNU ld treats them: a global
one fetches the archive member that defines it, and the executable exports a default-visible or
protected definition of any of them, so a library can call back into the program. When every
`DT_NEEDED` name of the library is an input's SONAME, its global undefined names are checked: one
that no object, archive or shared input defines is an error, and so is one only a hidden
definition provides ("hidden symbol ... is referenced by shared object"). A library with other
dependencies may find its names there, so it is not checked.

A COPY relocation of a library's protected data is refused: the library's own code reads its
definition in place and would never see the copy.

The linker defines `_GLOBAL_OFFSET_TABLE_`, `_DYNAMIC`, `__dso_handle`, the init, fini and
preinit array bounds, `__ehdr_start`, `__executable_start`, `_etext`, `_edata`, `__bss_start`,
`_end` and `__GNU_EH_FRAME_HDR` when they are referenced and undefined. The runtime does not
use GCC's `crtbegin.o` or `crtend.o`. The linker supplies `__dso_handle` (zero, as in an
executable), the `.eh_frame` terminator and `PT_GNU_EH_FRAME`, which libgcc's unwinder finds
with `dl_iterate_phdr`. No transactional-memory clone tables are registered.

## Layout

The output is a fixed-address `ET_EXEC` at 0x400000. Its file offsets equal its virtual
addresses minus the base. It has three page-aligned `PT_LOAD` segments:

- R: headers, `.interp`, `.hash`, `.dynsym`, `.dynstr`, `.gnu.version`, `.gnu.version_r`,
  `.rela.dyn`, `.rodata`, `.gcc_except_table`, `.eh_frame_hdr`, `.eh_frame`
- RX: `.init`, `.plt`, `.text`, `.fini`
- RW: `.tdata`, `.tbss`, `.preinit_array`, `.init_array`, `.fini_array`, `.data.rel.ro`,
  `.dynamic`, `.got`, `.data`, `.bss`

Input sections map by name and flags. Init, fini and preinit arrays sort by their numeric
priority suffix, with unsuffixed contributions last. `.init` and `.fini` are concatenated in
input order, so `crti.o`'s prologue and `crtn.o`'s epilogue enclose any others; NOP fill keeps
the fall-through valid. `.tbss` takes TLS-block space but no image space. `PT_TLS` covers
`.tdata` and `.tbss`, starting at their common alignment. Note sections, `.comment`, debug
sections and `SHF_EXCLUDE` sections are dropped. `.ctors`, `.dtors`, `SHT_REL` and IFUNC
definitions are rejected.

Section headers describe the output sections for inspection tools. The loader reads only
program headers.

## Relocations and dynamic linking

All imports are bound eagerly: `DT_FLAGS` has `DF_BIND_NOW` and `DT_FLAGS_1` has `DF_1_NOW`.

- A `PLT32` call to a shared function goes through an 8-byte stub, `jmp *slot(%rip)`.
- `GOTPCREL`, `GOTPCRELX` and `REX_GOTPCRELX` use an 8-byte GOT slot without relaxation. A
  local or linked definition fills the slot at link time. An unresolved weak reference such
  as `crti.o`'s `__gmon_start__` leaves zero. A shared definition gets `R_X86_64_GLOB_DAT`.
- `PC32`, `32` and `32S` to shared data allocate a copy in `.bss` with `R_X86_64_COPY`. GCC's
  PIE code accesses external data that way. The executable exports the copy with its version
  so the library binds to it. One copy serves every name the library gives that object
  (`environ`, `__environ` and `_environ`), and the executable exports each of them. The same
  references to a shared function are rejected. Canonical PLT addresses are not implemented.
- `R_X86_64_64` to a shared symbol in writable data becomes a dynamic `R_X86_64_64`. In
  read-only data it is rejected.
- TLS is local-exec for the executable's own block. The TP offset is `S − tls_start −
  align_up(tls_size, tls_align)` (psABI variant II). `GOTTPOFF` uses a GOT slot that holds that
  constant. General-dynamic and local-dynamic sequences relax to local-exec (psABI §11.2). TLS
  imported from shared objects is rejected.
- `GOTOFF64`, `GOTPC32`, `PC64`, `SIZE32`, `SIZE64`, `DTPOFF32` and `DTPOFF64` follow the psABI
  table.

`.dynsym` holds the imports, copy-relocated definitions and exported definitions. `.hash` is a
SysV hash table. `.gnu.version_r` has one `Verneed` per providing SONAME and one `Vernaux` per
version. Unversioned imports use index 1.

`.eh_frame` inputs drop FDEs whose initial-location relocation targets a discarded section, and
CIE pointers are rewritten. `.eh_frame_hdr` has a sorted table of initial locations when every
CIE's FDE encoding is `pcrel|sdata4`, `udata4` or `absptr`. Otherwise its count and table are
omitted, and the unwinder searches linearly.

The ELF gABI, AMD64 psABI §§4.4, 5.2, 11.2, LSB symbol versioning and the LSB `.eh_frame_hdr`
format are the references.

## AArch64

The same linker links AArch64 Linux executables (#1991). Its inputs must all be of one machine.
The loader is `/lib/ld-linux-aarch64.so.1`. ycxx's part of the runtime is
`lib/ycxx/aarch64-unknown-linux-gnu/` beside the binary's directory, and glibc's comes from the host
or `--sysroot`. The relocations are aaelf64's:

- CALL26 and JUMP26 to a shared function go through a 16-byte PLT stub
  (`adrp x16; ldr x17; add x16; br x17`).
- ADR_GOT_PAGE and LD64_GOT_LO12_NC use GOT slots, with GLOB_DAT for an import. A symbol the
  executable defines gets no slot (#2022): the ADRP takes its page and the LDR becomes an ADD of
  its low 12 bits, the same decision for both relocations of a pair.
- Direct references to shared data get a COPY relocation.
- TLS initial exec uses GOT slots. Local exec is applied directly, and TLS descriptor sequences
  relax to local exec (`movz`, `movk`, `nop`, `nop`). Thread pointer offsets follow variant I,
  past the 16-byte thread control block.
- `.eh_frame` pointers, ycxx's and GCC's, are PREL32 words, and the personality and type cells
  they reach ABS64 words. `.eh_frame` is filtered and gets `.eh_frame_hdr` as on x86-64.

Segments start on 64 KiB boundaries, so that 4, 16 and 64 KiB page kernels load the image.

An executable exports its definitions of the names a linked shared object references, as well
as of those it defines, so that the loader binds the library to them (both machines).

## AArch64 shared objects

With `options::soname`, the linker writes an AArch64 `ET_DYN` instead (#1991, #2022): no
interpreter or `PT_PHDR`, addresses from zero, `DT_SONAME` in place of `DT_DEBUG`, and every
default-visible or protected definition in `.dynsym`. A name is preemptible when it is a
default-visible definition or undefined (gABI, "Symbol Table"):

- CALL26 and JUMP26 to a preemptible name go through a PLT entry whose GOT slot takes a
  JUMP_SLOT relocation in `.rela.plt` (`DT_JMPREL`, `DT_PLTRELSZ`, `DT_PLTREL`, `DT_PLTGOT`).
  Binding stays eager.
- ADR_GOT_PAGE and LD64_GOT_LO12_NC of a preemptible name take GLOB_DAT; of any other, they are
  relaxed as in an executable.
- ABS64 in writable data takes ABS64 of a preemptible name, or RELATIVE (first in `.rela.dyn`)
  with the address as its addend. In read-only data it is refused: there are no text relocations.
- PREL32, PREL64 and PREL16 of a preemptible definition are allowed only in `.eh_frame` and
  `.gcc_except_table`, which describe this object's own code. The position-dependent relocations
  (ADR_PREL_PG_HI21, ADD and LDST lo12, ADR_PREL_LO21, the branches) are refused for a
  preemptible name, and ABS32, ABS16 and MOVW always.
- TLS sections and relocations, and `.preinit_array` (the loader runs only an executable's), are
  refused. An undefined hidden name is an error unless it is weak: then its address is zero, its
  GOT accesses keep a slot that holds zero (a PC-relative address cannot be zero), its ABS64 is
  the constant addend, and it has no dynamic symbol. A default-visible weak undefined name stays
  preemptible, with a WEAK `.dynsym` entry.
- A definition bound STB_GNU_UNIQUE keeps that binding in `.dynsym`, and the header then says
  ELFOSABI_GNU.

Undefined names get no `DT_NEEDED`: the driver takes no shared object inputs with `-shared`, and the
loader binds them in the process's global scope.

The object's `__dso_handle` is the linker's, hidden, in `.bss`. When the object's code references
it, it is registering destructors with `__cxa_atexit` under that handle (Itanium C++ ABI §3.3.5),
and they must run before the loader unmaps the object. Without a C++ runtime's startup file, the
linker supplies the call: a seven-instruction function at the end of `.text` loads
`__cxa_finalize` from a GOT slot with a weak GLOB_DAT relocation, returns if it is zero, and
otherwise tail-calls it with `&__dso_handle`. A RELATIVE relocation puts its address first in
`.fini_array`, which the loader runs last to first, so it runs after the object's own fini
functions. It is skipped when the object defines `__cxa_finalize` itself.

## Verification

`unit.linux_hosted` runs on x86-64 Linux:

- A C library program: `puts`, `fputs` to `stdout`, process arguments, a constructor before
  `main`, an `atexit` handler, buffered output into a pipe flushed at exit, and `main`'s status.
  It also checks `PT_INTERP`, `DT_NEEDED`, `BIND_NOW`, version needs and the `stdout` GOT import.
- A GCC `-fPIE` peer that reads `stdout` PC-relatively, through a copy relocation.
- libycxx's runtime: `new` and `delete`, a guarded static and an `int` exception. libgcc's
  unwinder finds the frames through `PT_GNU_EH_FRAME`. The same program without `-nostdlib++`
  fails with undefined symbols.
- Objects and archives from ycxx, and diagnostics for a missing definition and for
  `--dynamic-linker`.

`unit.linux_executable` and `unit.linux_archive` link their programs hosted as well. `std::string`,
`thread_local` in user code and `<iostream>` wait on the Linux header and code-generation gaps of
#1905. libycxx's own `thread_local` objects already exercise the local-dynamic relaxation.

`unit.aarch64_linux_shared` checks the AArch64 shared objects, the executables' relaxed GOT
and the exports for a library's references, against GCC's executables and libraries too: weak
references, `dlclose` with `__cxa_atexit` destructors, STB_GNU_UNIQUE, the protected COPY
refusal, archive members for a library's imports, a PLT and GOT over a page, and `dlsym` of
every export after a reload.

## Not covered

x86-64 shared output from this linker (#391; x86-64 has its leaf writer), shared objects with
`DT_NEEDED`, TLS in shared objects, PIE output, lazy binding, IFUNC definitions, canonical PLT
addresses for function pointers to shared functions, imported TLS and `-l`/`-L` library search.
These are tracked on #390 until they are needed.
