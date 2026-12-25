# Cross-compilation

ycxx compiles and links for Linux (x86-64 and AArch64), macOS (arm64), and WebAssembly (`wasm32`
and `wasm64`) from any host. Standard C++ and WASI targets require no external sysroot or host
cross-toolchain; versioned target triples enforce glibc and macOS deployment floors; and
declarative SDK bundles (`--sdk=`) opt into platform vendor APIs when needed.

## Quick start

Every `ycxx` binary includes all backends (x86-64, AArch64, WebAssembly), all object and
executable writers (ELF, Mach-O, Wasm), clean-room C23/POSIX-subset cross headers, and in-memory
ABI manifests. Pass `--target=<triple>`:

```sh
# 1. Zero-libc static Linux ELF (direct syscalls, no C library)
ycxx cxx --target=x86_64-linux-ycxx  hello.cpp -o hello-x86_64
ycxx cxx --target=aarch64-linux-ycxx hello.cpp -o hello-arm64

# 2. Zero-sysroot dynamic Linux ELF targeting a specific glibc floor
ycxx cxx --target=x86_64-linux-gnu.2.28  app.cpp -o app-x86_64
ycxx cxx --target=aarch64-linux-gnu.2.31 app.cpp -o app-arm64

# 3. Zero-SDK macOS arm64 object compilation with deployment-target checks
ycxx cxx --target=arm64-apple-macos14 -c app.cpp -o app-darwin.o

# 4. Zero-sysroot hosted WebAssembly (raw WASI preview 1)
ycxx cxx --target=wasm32-wasip1 hello.cpp -o hello.wasm
ycxx cxx --target=wasm64-wasip1 hello.cpp -o hello64.wasm

# 5. Vendor / platform SDKs (Metal, Cocoa, custom C libraries)
ycxx cxx --target=arm64-apple-macos14 --sdk=./macos14-sdk app.cpp -o app
```

## Architecture: four-tier cross-compilation

Traditional C++ cross-compilation breaks at three host boundaries: `/usr/include` headers, CRT
startup objects, and target `libc.so` / `libm.so` link libraries. `ycxx` isolates host
`/usr/include` whenever `--target` differs from the host and handles cross targets through four
clean-room tiers:

<figure style="margin:1.5rem 0;padding:1rem;border:1px solid var(--rule,#d0d7de);border-radius:10px;background:var(--surface,#f6f7f9);overflow-x:auto">
<svg viewBox="0 0 960 356" style="width:100%;min-width:720px;height:auto;display:block" role="img" aria-label="ycxx four-tier cross-compilation architecture">
  <defs>
    <marker id="ycxx-cross-arrow" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="6" markerHeight="6" orient="auto-start-reverse">
      <path d="M 0 1 L 10 5 L 0 9 z" fill="var(--muted,#6b737e)"/>
    </marker>
  </defs>

  <rect x="12" y="108" width="186" height="140" rx="10" fill="var(--bg,#ffffff)" stroke="var(--rule,#d0d7de)" stroke-width="1.5"/>
  <text x="105" y="136" text-anchor="middle" fill="var(--fg,#14171c)" font-size="13" font-weight="700" font-family="var(--sans,system-ui,sans-serif)">Single ycxx Binary</text>
  <text x="105" y="156" text-anchor="middle" fill="var(--muted,#4a525d)" font-size="11" font-family="var(--mono,monospace)">--target=&lt;triple&gt;</text>
  <line x1="28" y1="170" x2="182" y2="170" stroke="var(--rule,#d0d7de)" stroke-width="1"/>
  <text x="105" y="191" text-anchor="middle" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">x86-64 / AArch64 / Wasm</text>
  <text x="105" y="211" text-anchor="middle" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">ELF / Mach-O / Wasm</text>
  <text x="105" y="231" text-anchor="middle" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">Host /usr/include isolated</text>

  <path d="M 198 142 C 224 142, 220 49, 240 49" fill="none" stroke="var(--muted,#6b737e)" stroke-width="1.5" marker-end="url(#ycxx-cross-arrow)"/>
  <path d="M 198 166 C 224 166, 220 135, 240 135" fill="none" stroke="var(--muted,#6b737e)" stroke-width="1.5" marker-end="url(#ycxx-cross-arrow)"/>
  <path d="M 198 190 C 224 190, 220 221, 240 221" fill="none" stroke="var(--muted,#6b737e)" stroke-width="1.5" marker-end="url(#ycxx-cross-arrow)"/>
  <path d="M 198 214 C 224 214, 220 307, 240 307" fill="none" stroke="var(--muted,#6b737e)" stroke-width="1.5" marker-end="url(#ycxx-cross-arrow)"/>

  <rect x="244" y="14" width="464" height="70" rx="8" fill="var(--bg,#ffffff)" stroke="var(--done,#2b6be0)" stroke-width="1.5"/>
  <text x="260" y="36" fill="var(--done,#2b6be0)" font-size="12" font-weight="700" font-family="var(--sans,system-ui,sans-serif)">TIER 1 · *-linux-ycxx (Zero-Libc Static)</text>
  <text x="260" y="55" fill="var(--fg,#14171c)" font-size="12" font-family="var(--sans,system-ui,sans-serif)">libycxx raw hosted headers + direct Linux syscall PAL</text>
  <text x="260" y="73" fill="var(--muted,#4a525d)" font-size="11" font-family="var(--mono,monospace)">_start -&gt; SYS_write / mmap / exit_group</text>

  <rect x="244" y="100" width="464" height="70" rx="8" fill="var(--bg,#ffffff)" stroke="var(--accent,#b85800)" stroke-width="1.5"/>
  <text x="260" y="122" fill="var(--accent,#b85800)" font-size="12" font-weight="700" font-family="var(--sans,system-ui,sans-serif)">TIER 2 · *-linux-gnu.&lt;ver&gt; &amp; macos&lt;ver&gt;</text>
  <text x="260" y="141" fill="var(--fg,#14171c)" font-size="12" font-family="var(--sans,system-ui,sans-serif)">30 clean-room C23/POSIX headers + target_abi.h</text>
  <text x="260" y="159" fill="var(--muted,#4a525d)" font-size="11" font-family="var(--mono,monospace)">In-memory glibc manifests (DT_NEEDED + Verneed)</text>

  <rect x="244" y="186" width="464" height="70" rx="8" fill="var(--bg,#ffffff)" stroke="var(--ok,#1a7f45)" stroke-width="1.5"/>
  <text x="260" y="208" fill="var(--ok,#1a7f45)" font-size="12" font-weight="700" font-family="var(--sans,system-ui,sans-serif)">TIER 3 · wasm32-wasip1 &amp; wasm64-wasip1</text>
  <text x="260" y="227" fill="var(--fg,#14171c)" font-size="12" font-family="var(--sans,system-ui,sans-serif)">libycxx raw WASI preview 1 PAL (no wasi-libc)</text>
  <text x="260" y="245" fill="var(--muted,#4a525d)" font-size="11" font-family="var(--mono,monospace)">_start / _initialize -&gt; wasi_snapshot_preview1</text>

  <rect x="244" y="272" width="464" height="70" rx="8" fill="var(--bg,#ffffff)" stroke="var(--code-v,#8a4baf)" stroke-width="1.5"/>
  <text x="260" y="294" fill="var(--code-v,#8a4baf)" font-size="12" font-weight="700" font-family="var(--sans,system-ui,sans-serif)">TIER 4 · --sdk=&lt;dir&gt; / --sysroot=&lt;dir&gt;</text>
  <text x="260" y="313" fill="var(--fg,#14171c)" font-size="12" font-family="var(--sans,system-ui,sans-serif)">Declarative ycxx-sdk.json (includes, libs, frameworks)</text>
  <text x="260" y="331" fill="var(--muted,#4a525d)" font-size="11" font-family="var(--mono,monospace)">Overrides bundled headers for vendor/platform APIs</text>

  <line x1="708" y1="49" x2="750" y2="49" stroke="var(--muted,#6b737e)" stroke-width="1.5" marker-end="url(#ycxx-cross-arrow)"/>
  <line x1="708" y1="135" x2="750" y2="135" stroke="var(--muted,#6b737e)" stroke-width="1.5" marker-end="url(#ycxx-cross-arrow)"/>
  <line x1="708" y1="221" x2="750" y2="221" stroke="var(--muted,#6b737e)" stroke-width="1.5" marker-end="url(#ycxx-cross-arrow)"/>
  <line x1="708" y1="307" x2="750" y2="307" stroke="var(--muted,#6b737e)" stroke-width="1.5" marker-end="url(#ycxx-cross-arrow)"/>

  <rect x="756" y="21" width="192" height="56" rx="8" fill="var(--bg,#ffffff)" stroke="var(--rule,#d0d7de)" stroke-width="1.2"/>
  <text x="852" y="45" text-anchor="middle" fill="var(--fg,#14171c)" font-size="12" font-weight="600" font-family="var(--sans,system-ui,sans-serif)">Static Linux ELF</text>
  <text x="852" y="64" text-anchor="middle" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">0 dynamic dependencies</text>

  <rect x="756" y="107" width="192" height="56" rx="8" fill="var(--bg,#ffffff)" stroke="var(--rule,#d0d7de)" stroke-width="1.2"/>
  <text x="852" y="131" text-anchor="middle" fill="var(--fg,#14171c)" font-size="12" font-weight="600" font-family="var(--sans,system-ui,sans-serif)">Dynamic ELF / Mach-O</text>
  <text x="852" y="150" text-anchor="middle" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">glibc &gt;= 2.xx / macOS &gt;= N</text>

  <rect x="756" y="193" width="192" height="56" rx="8" fill="var(--bg,#ffffff)" stroke="var(--rule,#d0d7de)" stroke-width="1.2"/>
  <text x="852" y="217" text-anchor="middle" fill="var(--fg,#14171c)" font-size="12" font-weight="600" font-family="var(--sans,system-ui,sans-serif)">WASI .wasm Module</text>
  <text x="852" y="236" text-anchor="middle" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">wasmtime / browser</text>

  <rect x="756" y="279" width="192" height="56" rx="8" fill="var(--bg,#ffffff)" stroke="var(--rule,#d0d7de)" stroke-width="1.2"/>
  <text x="852" y="303" text-anchor="middle" fill="var(--fg,#14171c)" font-size="12" font-weight="600" font-family="var(--sans,system-ui,sans-serif)">Native Platform App</text>
  <text x="852" y="322" text-anchor="middle" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">Vendor libs &amp; SDKs</text>
</svg>
<figcaption style="font-size:.82rem;color:var(--muted,#4a525d);margin-top:.6rem;text-align:center">How <code>ycxx</code> selects headers, PAL/runtime layers, and link inputs per target triple without touching host <code>/usr/include</code>.</figcaption>
</figure>

### 1. Zero-libc static Linux (`*-linux-ycxx`)

Instead of bundling a third-party C library like musl to produce static Linux binaries, `libycxx`
implements a clean-room direct-syscall Platform Abstraction Layer (`linux_syscall`) for `x86_64`
and `aarch64`. Memory allocation, console I/O, clocks, entropy (`getrandom`), environment lookup,
and process exit invoke the Linux kernel directly via `syscall` / `svc #0`. `ycxx` pairs this
with a minimal `_start` stub that passes `argc`, `argv`, and `envp` and terminates via
`SYS_exit_group` (#3678).

### 2. In-memory ABI manifests (`*-linux-gnu.<ver>`)

Linking a dynamic Linux executable does not require the implementation of `libc.so.6` or
`libm.so.6` — only each shared library's SONAME, exported symbol names, symbol kinds, and GNU
symbol version tags (`GLIBC_2.2.5`, `GLIBC_2.17`, `GLIBC_2.28`, ...). `ycxx` embeds compact,
read-only in-memory ABI manifests (`src/link/abi_manifest.cppm`) alongside clean-room glibc
startup objects (`linux_glibc_startup_elf`). With `--target=x86_64-linux-gnu.2.28`, the built-in
ELF linker resolves symbols against the version-filtered manifest and emits `DT_NEEDED`,
`.gnu.version`, and `.gnu.version_r` directly — with no host `.so` files and no on-disk stub
generation (#3679, #3700).

### 3. Clean-room C23 + POSIX-subset headers and availability diagnostics

When cross-compiling without `--sysroot` or `--sdk`, `ycxx` resolves C headers from 30 bundled
clean-room headers under `resources/cross/include/`, parameterized by per-`(os, arch)` ABI layout
tables (`ycxx_abi/target_abi.h`). Versioned triples define `__YCXX_TARGET_GLIBC_MAJOR__` /
`__YCXX_TARGET_GLIBC_MINOR__` or `__ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__`, so calling an
API newer than the target floor produces a compile-time diagnostic (#3676, #3680):

```text
error: static assertion failed: getrandom requires glibc 2.25 or newer
error: static assertion failed: timespec_getres requires macOS 13.0 or newer
```

### 4. Zero-sysroot WebAssembly / WASI

Both `wasm32-wasip1` and `wasm64-wasip1` default to `libycxx`'s raw WASI Preview 1 PAL when no
external sysroot is supplied (#3682). Hosted C++ programs compile and link without `wasi-libc`,
while `--sysroot=<wasi-libc>` remains available when a full C library is needed.

### 5. Per-target runtime cache and portable SDK bundles

Target runtimes live in a content-addressed cache under `$XDG_CACHE_HOME/ycxx/runtimes` (or
`YCXX_RUNTIME_CACHE_DIR`), inspected and managed with `ycxx runtime path|status|prewarm|clean`
(#3677). For vendor APIs outside C23/POSIX, pass `--sdk=<dir>` pointing to a directory containing
`ycxx-sdk.json` (#3681):

```json
{
  "schema": 1,
  "target": "arm64-apple-macos14",
  "include_dirs": ["usr/include"],
  "lib_dirs": ["usr/lib"],
  "frameworks": ["System/Library/Frameworks"]
}
```

`ycxx` validates that the bundle matches `--target` and attaches a cross-target `note:` pointing
to `--sysroot=<path>` or `--sdk=<bundle>` whenever a vendor header cannot be found.

## How ycxx compares to Zig

Zig (`zig cc` / `zig c++`) popularized out-of-the-box cross-compilation with versioned target
triples. Both toolchains eliminate manual sysroot setup, but they take opposite approaches to C
libraries and link stubs:

<figure style="margin:1.5rem 0;padding:1rem;border:1px solid var(--rule,#d0d7de);border-radius:10px;background:var(--surface,#f6f7f9);overflow-x:auto">
<svg viewBox="0 0 960 296" style="width:100%;min-width:720px;height:auto;display:block" role="img" aria-label="Architecture comparison between Zig and ycxx cross-compilation">
  <rect x="12" y="14" width="456" height="268" rx="10" fill="var(--bg,#ffffff)" stroke="var(--rule,#d0d7de)" stroke-width="1.5"/>
  <text x="30" y="42" fill="var(--fg,#14171c)" font-size="14" font-weight="700" font-family="var(--sans,system-ui,sans-serif)">Zig (zig cc / zig c++)</text>
  <text x="30" y="61" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">Bundled third-party libc sources + on-demand compilation</text>

  <rect x="28" y="78" width="424" height="48" rx="6" fill="var(--surface,#f6f7f9)" stroke="var(--rule,#d0d7de)"/>
  <text x="42" y="98" fill="var(--fg,#14171c)" font-size="12" font-weight="600" font-family="var(--sans,system-ui,sans-serif)">1. Ships full C source trees &amp; headers</text>
  <text x="42" y="116" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">musl, glibc headers, mingw-w64, wasi-libc, libcxx</text>

  <rect x="28" y="136" width="424" height="48" rx="6" fill="var(--surface,#f6f7f9)" stroke="var(--rule,#d0d7de)"/>
  <text x="42" y="156" fill="var(--fg,#14171c)" font-size="12" font-weight="600" font-family="var(--sans,system-ui,sans-serif)">2. Compiles target libc &amp; CRT on first use</text>
  <text x="42" y="174" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">Builds musl, CRT, and stub .so files into zig-cache</text>

  <rect x="28" y="194" width="424" height="48" rx="6" fill="var(--surface,#f6f7f9)" stroke="var(--rule,#d0d7de)"/>
  <text x="42" y="214" fill="var(--fg,#14171c)" font-size="12" font-weight="600" font-family="var(--sans,system-ui,sans-serif)">3. Links via LLD / Zig linker against stubs</text>
  <text x="42" y="232" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">Synthesizes dummy glibc .so libraries from .abilist</text>

  <text x="30" y="266" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">Strength: Broad legacy C, Windows, and musl coverage.</text>

  <rect x="492" y="14" width="456" height="268" rx="10" fill="var(--bg,#ffffff)" stroke="var(--accent,#b85800)" stroke-width="1.5"/>
  <text x="510" y="42" fill="var(--fg,#14171c)" font-size="14" font-weight="700" font-family="var(--sans,system-ui,sans-serif)">ycxx</text>
  <text x="510" y="61" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">Clean-room C++26 PAL + in-memory ABI manifests</text>

  <rect x="508" y="78" width="424" height="48" rx="6" fill="var(--surface,#f6f7f9)" stroke="var(--done,#2b6be0)"/>
  <text x="522" y="98" fill="var(--fg,#14171c)" font-size="12" font-weight="600" font-family="var(--sans,system-ui,sans-serif)">1. Zero third-party libc sources</text>
  <text x="522" y="116" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">Direct Linux &amp; WASI PAL in libycxx + 30 C23 headers</text>

  <rect x="508" y="136" width="424" height="48" rx="6" fill="var(--surface,#f6f7f9)" stroke="var(--accent,#b85800)"/>
  <text x="522" y="156" fill="var(--fg,#14171c)" font-size="12" font-weight="600" font-family="var(--sans,system-ui,sans-serif)">2. No dummy .so generation on disk</text>
  <text x="522" y="174" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">ELF linker reads compact in-memory ABI manifests</text>

  <rect x="508" y="194" width="424" height="48" rx="6" fill="var(--surface,#f6f7f9)" stroke="var(--ok,#1a7f45)"/>
  <text x="522" y="214" fill="var(--fg,#14171c)" font-size="12" font-weight="600" font-family="var(--sans,system-ui,sans-serif)">3. Compile-time OS/libc version checks</text>
  <text x="522" y="232" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">Rejects newer APIs before linking; --sdk= for vendors</text>

  <text x="510" y="266" fill="var(--muted,#4a525d)" font-size="11.5" font-family="var(--sans,system-ui,sans-serif)">Strength: Tiny footprint, instant cold links, clean-room.</text>
</svg>
<figcaption style="font-size:.82rem;color:var(--muted,#4a525d);margin-top:.6rem;text-align:center">Architectural contrast between Zig's bundled-libc compilation model and <code>ycxx</code>'s direct-PAL and in-memory manifest model.</figcaption>
</figure>

| Dimension | Zig (`zig cc` / `zig c++`) | ycxx (`ycxx cxx`) |
| --- | --- | --- |
| Static Linux binaries | Bundles and compiles `musl` from C sources on first use. | `*-linux-ycxx` uses `libycxx`'s direct-syscall Linux PAL — zero libc. |
| Dynamic glibc targeting | Synthesizes dummy `libc.so` stubs on disk from `.abilist` and compiles glibc CRT files. | Built-in ELF linker reads compact in-memory ABI manifests + clean-room `_start` directly — zero stub files on disk. |
| Version-floor checks | Symbol versioning at link time (`-gnu.2.28`); headers come from bundled glibc. | Both compile-time header diagnostics (`getrandom requires glibc 2.25` / `macOS 13.0`) and link-time version filtering. |
| WebAssembly / WASI | Bundles and compiles `wasi-libc` from source. | `wasm32-wasip1` and `wasm64-wasip1` use `libycxx` raw WASI PAL by default (`--sysroot` optional). |
| C header footprint & provenance | Hundreds of megabytes of upstream glibc, musl, mingw, and wasi-libc headers & sources. | 30 clean-room C23 + POSIX-subset headers with per-`(os, arch)` ABI tables; zero third-party libc code. |
| macOS & vendor APIs | Ships libSystem `.tbd` stubs for basic links; full Cocoa/Metal needs Xcode SDK. | Zero-SDK C23/POSIX compilation out of the box; declarative `--sdk=<dir>` (`ycxx-sdk.json`) for vendor SDKs. |
| Runtime caching | Global `zig-cache` populated by compiling C/C++ runtime sources on demand. | Content-addressed per-target cache (`ycxx runtime`) integrated with the resident query engine. |

## Target matrix

| Target triple | Headers | Compile (`-c`) | Link | Notes |
| --- | --- | --- | --- | --- |
| `x86_64-linux-ycxx` | `libycxx` raw PAL | Zero sysroot | Static ELF (zero sysroot) | Direct Linux x86-64 syscalls; no libc. |
| `aarch64-linux-ycxx` | `libycxx` raw PAL | Zero sysroot | Static ELF (zero sysroot) | Direct Linux AArch64 syscalls; no libc. |
| `x86_64-linux-gnu.<ver>` | Clean-room C23/POSIX | Zero sysroot | Dynamic ELF (in-memory ABI manifest) | Versioned glibc floor (e.g. `2.17`, `2.28`, `2.31`). |
| `aarch64-linux-gnu.<ver>` | Clean-room C23/POSIX | Zero sysroot | Dynamic ELF (in-memory ABI manifest) | Versioned glibc floor (e.g. `2.17`, `2.28`, `2.31`). |
| `arm64-apple-macos<ver>` | Clean-room C23/POSIX | Zero SDK | Native macOS or `--sdk=` | Deployment version checks (e.g. `macos14`). |
| `wasm32-wasip1` | `libycxx` raw WASI | Zero sysroot | WASI `.wasm` (zero sysroot) | Optional `--sysroot=<wasi-libc>`. |
| `wasm64-wasip1` | `libycxx` raw WASI | Zero sysroot | WASI `.wasm` (zero sysroot) | 64-bit WebAssembly with raw WASI layers. |

## Try it in the browser

Try cross-compilation live on [ycxx.org/try](https://ycxx.org/try/): pick `x86_64-pc-linux-gnu`,
`arm64-apple-darwin`, `x86_64-linux-ycxx`, `aarch64-linux-ycxx`, or `wasm32-wasip1` to inspect
L1/L2 IR and target assembly and download the compiled ELF, Mach-O, or Wasm artifact.
