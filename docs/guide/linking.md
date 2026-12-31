# Objects, linking and the ABI

This guide covers the objects, executables and libraries ycxx produces on arm64 macOS and x86-64
Linux, the calling conventions it follows, and how its code links and unwinds together with code
built by GCC, Clang and the system tools.

## Mach-O executables and dylibs (arm64 macOS)

The arm64 Mach-O linker preserves supported cleanup-free and cleanup-only DWARF frames from input
objects. It resolves PC-relative GOT words at nonzero offsets in independently assembled objects.
[Mach-O unwind support #72](https://github.com/yrashk/ycxx/issues/72) ·
[#782](https://github.com/yrashk/ycxx/issues/782)

### Build a leaf dylib

On arm64 macOS, `ycxx cxx -shared -fPIC -nostdlib leaf.cpp -o libleaf.dylib` builds a signed
freestanding dylib with strong function exports and private zero-initialized writable storage.
It can be loaded by a platform executable or the
ycxx rule worker. Set its install name with `-Wl,-install_name,<name>`.
[Leaf dylib support](../design/darwin-shared-output.md)

### Link against a dylib

Link a native arm64 executable against a leaf dylib with
`ycxx cxx main.cpp staging/libprovider.dylib -o app`. The loader uses the provider's recorded
install name. [Explicit dylib inputs](../design/darwin-dylib-input.md)

## Static ELF executables and archives (x86-64 Linux)

Static x86-64 Linux executables resolve `R_X86_64_GOTPCREL` through GOT slots. A slot for an
unresolved weak symbol contains zero. [#979](https://github.com/yrashk/ycxx/issues/979)

- Static links of explicit x86-64 ELF objects keep the first COMDAT group for each signature,
  including its code, data and relocations. Archive members keep their groups, in `ycxx archive`
  too, and the link keeps the first group it loads. [#422](https://github.com/yrashk/ycxx/issues/422)
- Static x86-64 ELF links accept supported objects and selected archive members with GNU IBT and
  SHSTK properties when the inputs have no such feature in common.
  [#1367](https://github.com/yrashk/ycxx/issues/1367)
- ycxx ELF objects record function types and code sizes. The ELF linker accepts supported
  system-assembled objects with function symbols and the GNU-built libycxx static linkage-marker
  object. Symbol names can share suffixes in an input string table.
  [#428](https://github.com/yrashk/ycxx/issues/428), [#419](https://github.com/yrashk/ycxx/issues/419),
  [#484](https://github.com/yrashk/ycxx/issues/484)
- For mixed Linux objects, the pinned libycxx `<cstddef>` byte operator uses the same Itanium
  linkage name in ycxx, GCC and Clang. [#64](https://github.com/yrashk/ycxx/issues/64)
- A duplicate-symbol report identifies both defining objects or archive members, including
  freestanding ELF links with `-nostdlib`. Check for a repeated link input or for a non-inline
  function defined in both translation units.
  [C++ one-definition rule](https://eel.is/c++draft/basic.def.odr)
- Freestanding AArch64 Linux links accept Clang's producer metadata in `.comment` and its local
  data mapping symbols. [#3452](https://github.com/yrashk/ycxx/issues/3452)
- Namespace-scope objects with destructors, and block-scope statics, work in freestanding
  (`-nostdlib`) x86-64 and AArch64 Linux executables. The startup supplies `__cxa_atexit`, a
  hidden `__dso_handle` and single-threaded `__cxa_guard_*` functions when the objects reference
  them and do not define them, GCC's and Clang's objects included. It runs the destructors, the
  last registered first, after main returns. Past 32768 registrations, `__cxa_atexit` returns -1.
  Hosted links take these from glibc and libycxx.
  [#400](https://github.com/yrashk/ycxx/issues/400), [#655](https://github.com/yrashk/ycxx/issues/655)
- AArch64 Linux static links accept GCC objects with valid `.ARM.attributes` and zero or omitted
  BTI, PAC and GCS feature flags. Feature assertions and mandatory subsections that ycxx cannot
  interpret still produce diagnostics. [#3471](https://github.com/yrashk/ycxx/issues/3471),
  [#2024](https://github.com/yrashk/ycxx/issues/2024)

### Package Linux objects into a static library

`ycxx archive -o libexample.a example.o` creates or replaces a deterministic indexed GNU archive
from supported x86-64 ELF objects. Static links accept these archives and compatible archives
from system `ar`.

- Place an archive after the inputs that reference its members, and include at least one source
  or ordinary object.
- Resident links reread explicit archives on each request.

[#389](https://github.com/yrashk/ycxx/issues/389), [#388](https://github.com/yrashk/ycxx/issues/388),
[#951](https://github.com/yrashk/ycxx/issues/951)

## WebAssembly objects, archives and static links

`ycxx` emits standard WebAssembly 3.0 relocatable `.o` objects (`linking` v2, `reloc.CODE`,
`reloc.DATA`, `target_features`, with 64-bit `memory64` / `table64` limits on `wasm64`), packages
them into deterministic indexed GNU archives via `ycxx archive -o libmod.a mod.o`, and links
standalone `.wasm` modules with its native static WebAssembly linker (`src/link/wasm`)
([#2548](https://github.com/yrashk/ycxx/issues/2548),
[#2604](https://github.com/yrashk/ycxx/issues/2604),
[#2816](https://github.com/yrashk/ycxx/issues/2816)):

- **Memory layout and synthetic symbols:** `--stack-first` with a 16-byte-aligned 64 KiB default
  shadow stack (`-Wl,-z,stack-size=N` overrides), synthesizing `__stack_pointer`, `__stack_low`,
  `__stack_high`, `__global_base`, `__data_end`, `__heap_base`, `__dso_handle`,
  `__indirect_function_table` (`--table-base=1`), and `__wasm_call_ctors` (ascending priority).
- **Archive rescanning and interoperability:** `ycxx` rescans archives across all inputs to a
  global fixed point (matching `wasm-ld`), deduplicates COMDAT groups, and interoperates both ways
  with Clang 23 objects and `wasm-ld` on `wasm32` and `wasm64`.
- **Hosted WASI link order:**
  - `wasm32-wasip1`: `crt1-command.o` (or `crt1-reactor.o` under `-mexec-model=reactor`), user
    operands, `libycxx.a`, `libycxx-abi.a` (omitted by `-nostdlib++`),
    `libc-printscan-long-double.a`, `libm.a`, `libc.a`, and `libclang_rt.builtins.a`.
  - `wasm64-wasip1`: synthesized guarded `_initialize` (under `-mexec-model=reactor`), user
    operands, `libycxx.a`, `libycxx-abi.a`, and `libycxx-wasi-crt.a` (no C sysroot required).
  - `-nostdlib` omits all startup objects and default libraries for freestanding `.wasm` links;
    `-nostartfiles` and `-nodefaultlibs` control startup and default libraries independently.

## Position-independent code, dynamic links and shared libraries

### Position-independent code

- For x86-64 Linux, `-fPIC` selects explicit position-independent object mode and defines
  `__PIC__` and `__pic__` as `2`, and `-fpic` defines them as `1`.
- arm64 Darwin code is always position independent: both are always `2`, and the PIC options
  change nothing, as with Clang.
- The last of `-fpic`, `-fPIC` and `-fno-pic` wins.

[#983](https://github.com/yrashk/ycxx/issues/983), [#1089](https://github.com/yrashk/ycxx/issues/1089)

### Explicit dynamic links

An explicit dynamic link uses ycxx's startup and the target loader. Supply the absolute target
interpreter path and explicit, self-contained shared objects with GNU or SysV hash tables and
slash-free SONAMEs. The executable can directly call their exported, unversioned functions. The
executable exports nothing, so each library's own undefined names must come from the other
libraries. The loader must be able to find each SONAME when the executable runs, and its
finalization runs the libraries' `.fini_array` after `main` returns. This works for x86-64 and
AArch64 Linux. [#390](https://github.com/yrashk/ycxx/issues/390) ·
[#1991](https://github.com/yrashk/ycxx/issues/1991)

```sh
build/bin/ycxx cxx --target=x86_64-pc-linux-gnu -nostdlib --dynamic-linker="$target_loader" \
  example.cpp "$target_library" -o example
```

### Shared libraries (x86-64 Linux)

On x86-64 Linux, `-shared` emits a loadable leaf shared library from position-independent C++ or
supported ELF object inputs. Its strong, default-visible function definitions are available to
`dlopen` callers and to native and system linkers. The SONAME defaults to the output basename.
Use `-Wl,-soname,NAME` to specify a different one. [#391](https://github.com/yrashk/ycxx/issues/391)

```sh
build/bin/ycxx cxx --target=x86_64-pc-linux-gnu -shared -fPIC -nostdlib provider.cpp -o libprovider.so
```

### Shared libraries (AArch64 Linux)

On AArch64 Linux, `-shared -nostdlib -fPIC` writes a shared object from C++ sources or
position-independent ELF objects, ycxx's or GCC's. The SONAME is the output basename unless
`-Wl,-soname,NAME` gives one. [#1991](https://github.com/yrashk/ycxx/issues/1991) ·
[#2022](https://github.com/yrashk/ycxx/issues/2022)

```sh
build/bin/ycxx cxx --target=aarch64-unknown-linux-gnu -shared -fPIC -nostdlib provider.cpp -o libprovider.so
build/bin/ycxx cxx --target=aarch64-unknown-linux-gnu main.cpp libprovider.so -o main
```

- It exports its default-visible and protected functions and data. ycxx executables, GCC's
  executables and `dlopen` callers can use them.
- An executable's definition replaces the library's default-visible one of the same name, even
  in the library's own calls. Hidden definitions are not replaced. The library's undefined names
  are bound when it is loaded, to the executable's definitions or another library's.
- When a ycxx executable links the library, an archive on its command line can define the
  library's undefined names; the executable exports them. A name the library needs that nothing
  defines is a link error.
- Exceptions pass through the library's frames, and it can throw to GCC's code. A library that
  needs the C++ runtime (a throw, a cleanup, a vtable's type information) binds it when it is
  loaded, so the process needs that runtime as a shared library, as GCC's executables have it.
  ycxx's executables keep libycxx's runtime hidden, and refuse to link such a library.
- Destructors the library registers with `__cxa_atexit` run when `dlclose` unloads it.
- Thread-local storage in a shared object, `.preinit_array`, and code built without `-fPIC`, are
  refused.

ycxx's AArch64 code reaches every name another module could define through the GOT, as on x86-64.
When the name is defined in the same executable, or hidden in the same library, the linker gives
the code its direct address.

## Calling conventions on Linux

### Integers, pointers and variadic calls

Linux objects pass and return:

- `bool`
- 8-, 16-, 32- and 64-bit integers and enums
- pointers and references

Direct and function-pointer variadic calls accept promoted integer and pointer arguments.
Ordinary free variadic definitions with scalar INTEGER and SSE signatures support `<cstdarg>`,
including `va_arg(ap, double)`. A System V `va_list` can be passed between ycxx and separately
compiled code.

Use the host linker to link these objects with libc.
[#417](https://github.com/yrashk/ycxx/issues/417), [#412](https://github.com/yrashk/ycxx/issues/412),
[#399](https://github.com/yrashk/ycxx/issues/399), [#196](https://github.com/yrashk/ycxx/issues/196)

### Floating point

Fixed-prototype definitions and direct calls on x86-64 Linux also move `float` and `double`
arguments and results, directly and through function pointers. Variadic calls support the same
scalar floating values and promote an unnamed `float` to `double`. Direct call result types can
be deduced from `auto` or `decltype(auto)`.

`float` and `double` support:

- runtime addition, subtraction, multiplication, division and unary negation at their evaluation
  width
- the six comparisons
- conversion to `bool`
- conversions to and from every integer type
- `double` to `float`
- `__builtin_fabs`

[#643](https://github.com/yrashk/ycxx/issues/643)

x87 `long double` does the same with x87 instructions, and its fixed-prototype arguments and
results pass as GCC's do ([#645](https://github.com/yrashk/ycxx/issues/645)). So do classes
holding one by value, such as `std::chrono::duration<long double>`
([#1910](https://github.com/yrashk/ycxx/issues/1910)). Not yet:

- a `long double` through an ellipsis or `va_arg` ([#1909](https://github.com/yrashk/ycxx/issues/1909)),
  or a class through an ellipsis ([#196](https://github.com/yrashk/ycxx/issues/196))

See also:

- [Linux scalar floating-point ABI](../design/linux-scalar-floating-point.md)
- [Linux scalar floating-point operations](../design/linux-scalar-floating-point.md#runtime-arithmetic)
- [Linux scalar variadic floating-point ABI](../design/linux-floating-variadic-calls.md)
- [#441](https://github.com/yrashk/ycxx/issues/441)

### Aggregates

Fixed-prototype calls support passing and returning records trivial for calls by value under the
System V AMD64 classification. This covers free and member functions, lambdas, function templates
and calls through pointers. Supported records have:

- integral, enum, pointer, reference, `float` and `double` members
- members reached through bases, member classes, arrays and unions

These records pass in GPRs and XMM registers. Trivially copyable records over 16 bytes pass on
the stack and return through memory.

- Calls also support empty classes as parameters and results, including captureless closure
  results, through function pointers and in variadic functions too. That covers classes whose
  bases and members are all empty classes, such as the `overloaded` idiom `struct X : F, G { using F::operator(), G::operator(); }`. Like
  GCC and Clang, ycxx passes them in no register or stack slot up to 16 bytes, and empty bases
  beside data members add nothing. A larger one, such as `struct { E e[17]; }`, passes on the
  stack and returns through memory as with Clang; GCC passes nothing, and so does
  `-fcompat=gcc`: build objects that exchange such classes with GCC in that mode. A variadic
  function takes such a class, fixed or through `...`, only up to 16 bytes, and `va_arg` cannot
  read a class yet ([#196](https://github.com/yrashk/ycxx/issues/196)).
  [#641](https://github.com/yrashk/ycxx/issues/641)
- Supported classes that are not trivial for calls pass through memory, as on macOS. That
  includes classes made so by a member class, an array of them or a base class, for example
  through the member's user-provided copy constructor or destructor.
  [#1934](https://github.com/yrashk/ycxx/issues/1934)
- A class whose implicit move selects a member's constructor template, such as
  `template <class T> C(T&&)` beside a defaulted copy constructor, passes through memory as
  with Clang. GCC passes it in registers, and so does `-fcompat=gcc`: build objects that
  exchange such classes with GCC in that mode.
  [#2079](https://github.com/yrashk/ycxx/issues/2079)
- Records with named bit-fields or alignment specifiers up to 16 pass as GCC's and Clang's do:
  a bit-field counts as an integer over the bytes it occupies.
  [#1933](https://github.com/yrashk/ycxx/issues/1933)

[Linux integer aggregate ABI](../design/linux-integer-aggregates.md)

### Indirect results

On x86-64 Linux, the System V indirect result convention also covers an ownership wrapper whose
by-value member makes its implicit destructor nontrivial. The returned object is constructed in
the caller's storage. [#661](https://github.com/yrashk/ycxx/issues/661)

## Data, addresses and initializers across translation units

- ELF and Mach-O objects support static pointer initializers naming variables, array elements, or
  functions. The referenced symbol may be defined in a separate translation unit.
  [#101](https://github.com/yrashk/ycxx/issues/101)
- Ordinary namespace-scope references to supported scalar and array storage can bind at compile
  time or during ordered startup initialization. On Linux, generated code can access bindings and
  referents with internal linkage. [#367](https://github.com/yrashk/ycxx/issues/367)
- Linux x86-64 programs can read and write data and take the address of data and ordinary
  functions defined in another translation unit. Native static executables and host-linked
  objects support those addresses. [#414](https://github.com/yrashk/ycxx/issues/414) ·
  [#407](https://github.com/yrashk/ycxx/issues/407)

## Inline and template entities across translation units

Translation units that define the same inline functions and variables, template
instantiations, closures of inline functions and the static locals of inline functions link
together on all three targets, for example two sources that both include `<string>`. Each such
entity has one address and, for a static local, one initialization in the program, with ycxx's
linker or the system's, also beside GCC's and Clang's objects. ELF data goes in COMDAT groups as
GCC and Clang emit it. An inline variable, or a template's static data member, that is
initialized by code is initialized once, by the first unit that runs its initializer, under a
guard variable shared with GCC's and Clang's objects, and destroyed once at exit
([#400](https://github.com/yrashk/ycxx/issues/400)). An in-class `static inline` member of a
class template still needs a constant initializer
([#368](https://github.com/yrashk/ycxx/issues/368)).
[#1928](https://github.com/yrashk/ycxx/issues/1928) · [#2051](https://github.com/yrashk/ycxx/issues/2051)

On both targets, direct calls and saved pointers across translation units share one address for
external inline functions, with ycxx's linker or the system's. Ordinary namespace-scope
functions can use GNU hidden visibility, including coalesced inline and `constexpr` definitions.
Ordinary external non-inline namespace variables also preserve GNU hidden visibility across
declarations.
[#422](https://github.com/yrashk/ycxx/issues/422) · [#602](https://github.com/yrashk/ycxx/issues/602) ·
[#124](https://github.com/yrashk/ycxx/issues/124) · [#936](https://github.com/yrashk/ycxx/issues/936) ·
[#1085](https://github.com/yrashk/ycxx/issues/1085)

### Class-template members

- Both targets also link eligible in-class nonvirtual functions of namespace-scope class-template
  specializations across objects. Members of a specialization with a translation-unit-local type
  argument keep their code local. [#1051](https://github.com/yrashk/ycxx/issues/1051)
- On both native targets, class-template members can use the address of a named namespace object
  or an ordinary static data member as a template argument. Pointers to translation-unit-local
  objects give each translation unit its own specialization.
  [#1055](https://github.com/yrashk/ycxx/issues/1055)
- A fixed pointer parameter can also take a whole-object address converted to cv `void*` or the
  address of an array completed after its first declaration.
  [#1070](https://github.com/yrashk/ycxx/issues/1070)

### Destructors

Both targets link eligible nonthrowing, nonvirtual in-class and implicit destructors across
separate objects. A class-template destructor's explicit specialization can coalesce when its own
declaration is inline. Specializations naming translation-unit-local types retain local
destructor symbols.
[#1025](https://github.com/yrashk/ycxx/issues/1025) · [#1040](https://github.com/yrashk/ycxx/issues/1040)

### Shared variables and static data members

- External inline variables and static data members, of any type, and variable template
  specializations share one object across translation units on both targets when their
  initialization needs no runtime work. On Linux this lets two freestanding units
  using libycxx `<cstddef>` link with the pinned static library.
  [#432](https://github.com/yrashk/ycxx/issues/432) · [#903](https://github.com/yrashk/ycxx/issues/903)
- Constant-initialized arithmetic `static constexpr` data members of namespace-scope class
  templates have one address per externally linked specialization across translation units.
  Members of a specialization with an unnamed-namespace template argument keep their storage
  local. [#1038](https://github.com/yrashk/ycxx/issues/1038)

## Weak symbols, visibility and asm directives

### Weak symbols

- On both targets, an ordinary external namespace-scope function can use GNU `weak` so a strong
  definition in another object takes precedence. This covers the pinned libycxx debugger
  provider. [#937](https://github.com/yrashk/ycxx/issues/937) ·
  [#1085](https://github.com/yrashk/ycxx/issues/1085)
- On Linux x86-64, an ordinary external object declaration can use GNU `weak` for an undefined
  ELF reference, as in the pinned allocator's marker test.
  [#984](https://github.com/yrashk/ycxx/issues/984)

### Visibility

- On both targets, an ordinary external non-inline function can inherit GNU visibility from its
  enclosing namespace declaration and use it at an out-of-line definition.
  [#940](https://github.com/yrashk/ycxx/issues/940) · [#1085](https://github.com/yrashk/ycxx/issues/1085)
- On x86-64 and AArch64 Linux, namespace-scope `asm((expression));` can apply one `.hidden`
  directive to an ordinary ELF symbol. The expression supplies constant-evaluated `size()` and
  `data()` accessors. [#974](https://github.com/yrashk/ycxx/issues/974) ·
  [#1991](https://github.com/yrashk/ycxx/issues/1991)

### asm statements

- On Linux x86-64, statement-position `asm("int3");` and `asm volatile("int3");` emit a
  breakpoint that can resume at the next instruction.
  [#950](https://github.com/yrashk/ycxx/issues/950)
- On x86-64 Linux and arm64 macOS, GNU `asm volatile("" ::: "memory");` and the form without
  `volatile` give a compiler memory barrier that emits no instruction.
  [#1121](https://github.com/yrashk/ycxx/issues/1121)
- Input operands before the clobber, as in `asm volatile("" : : "r"(p) : "memory");`, are
  evaluated first, so `<cstring>` compiles. [#1890](https://github.com/yrashk/ycxx/issues/1890)

## Exceptions and unwinding with hosted code

### Unwinding through ycxx functions

On x86-64 Linux and arm64 macOS, an exception thrown by hosted peer code can unwind through
eligible cleanup-free ycxx functions with fixed scalar parameters and reach a handler in peer
code. This includes:

- calls through function pointers with fixed scalar prototypes
- calls in selected default member initializers of automatic scalar aggregates
- calls while producing trivial scalar aggregate results through the target's supported ABI

[#572](https://github.com/yrashk/ycxx/issues/572) · [#737](https://github.com/yrashk/ycxx/issues/737) ·
[#849](https://github.com/yrashk/ycxx/issues/849) · [#851](https://github.com/yrashk/ycxx/issues/851) ·
[#853](https://github.com/yrashk/ycxx/issues/853)

On x86-64 and AArch64 Linux, ycxx's functions have unwind information, so an exception passes
through any ycxx frame that has nothing to destroy, including inline functions, template
instantiations and lambdas. A `noexcept` function stops it and calls `std::terminate`.
[#1991](https://github.com/yrashk/ycxx/issues/1991) · [#1931](https://github.com/yrashk/ycxx/issues/1931)

### Throwing and catching

On x86-64 and AArch64 Linux, an eligible ycxx function can throw an `int` or a pointer to
optionally const-qualified `char`, `int`, or `void` to a hosted peer's handler.
[#2665](https://github.com/yrashk/ycxx/issues/2665)

A hosted GCC or Clang handler can also catch by const reference a named trivial record thrown by a
ycxx ELF object when the record is initialized explicitly and has one public `int` field. This
works with either producer RTTI flag. [#1237](https://github.com/yrashk/ycxx/issues/1237)

On x86-64 and AArch64 Linux, a `try` block whose only handler is `catch (...)` catches any
exception its body throws, after destroying the objects created there. The handler can rethrow
with `throw;`, return, break or continue, or throw an exception of its own. Try blocks can nest,
including inside handlers, lambdas and `noexcept` functions. [#2184](https://github.com/yrashk/ycxx/issues/2184)

A `try` block can also have any number of handlers that catch a class by reference or value,
such as `catch (const std::exception& e)` or `catch (Error value)`, optionally followed by `catch (...)`. The
first handler whose class is the exception's class or one of its public bases takes it, and an
exception no handler takes goes on to the enclosing `try` block or the caller. This works with
exceptions thrown by GCC- or Clang-compiled code and by libycxx, such as the `std::out_of_range`
from `vector::at`. In a `noexcept` function, such an exception calls `std::terminate` with the
exception still current. A by-value parameter is copied from the matched exception object or its
base subobject. An exception from the copy calls `std::terminate` before the handler's body starts.
[#2454](https://github.com/yrashk/ycxx/issues/2454) · [#2555](https://github.com/yrashk/ycxx/issues/2555)

A handler can also catch these integer and pointer types by value. The matching integer or
converted pointer initializes a separate parameter. Reassigning that parameter leaves the
original exception intact when `throw;` rethrows it. [#2665](https://github.com/yrashk/ycxx/issues/2665)

Further handler support and function `try` blocks are tracked in
[#89](https://github.com/yrashk/ycxx/issues/89).

A host-linked ycxx function can use one `catch (...)` to return an integer literal when a direct
call on its parameter to an externally defined `int(int)` function throws. It can also use one
`catch (int value)` to return the caught integer and let exceptions of other types reach the
hosted caller.

A union constructor destroys its active member when its body throws, and propagates an
exception from the member's initializer without destroying it.
[#578](https://github.com/yrashk/ycxx/issues/578) · [#583](https://github.com/yrashk/ycxx/issues/583) ·
[#919](https://github.com/yrashk/ycxx/issues/919) · [#738](https://github.com/yrashk/ycxx/issues/738)

### Cleanups during unwinding

On both hosts, a system-linked void function can destroy one initialized aggregate local on both
exits from an external `void()` call and let the original exception reach a peer handler.
[#663](https://github.com/yrashk/ycxx/issues/663) · [#781](https://github.com/yrashk/ycxx/issues/781)

On x86-64 and AArch64 Linux, a function's locals and temporaries with destructors are destroyed
when a call in their scope throws, and the exception continues out of the function.

The same holds for objects under construction or destruction: a constructor's completed bases and
members, an aggregate's or a lambda's completed elements, the members a destructor has not reached,
a `new`-expression's storage when the constructor throws, and a guarded static whose initializer
throws, which can be initialized again.
[#1932](https://github.com/yrashk/ycxx/issues/1932)

An array of a class is destroyed element by element, the last first, when the constructor of a
later element throws. A `throw` of an `int`, or of a class on x86-64 Linux, destroys the objects
pending in its function as a throwing call does.

On both Linux targets, a `throw` of a class with a constructor or destructor, or with bases,
builds the object in the runtime's exception memory and frees that memory if the constructor
throws. A peer's handler catches it by the class or a public base, and the runtime calls its
destructor after the handler, by a virtual base too when ycxx constructs the class (see
[Virtual base classes](classes.md#virtual-base-classes)). Other classes with a virtual base, and
classes aligned above 16 bytes, are refused at the `throw`. ycxx handlers catch supported class
objects by reference and by value. [#2454](https://github.com/yrashk/ycxx/issues/2454) ·
[#2555](https://github.com/yrashk/ycxx/issues/2555)
[#2050](https://github.com/yrashk/ycxx/issues/2050)

A function with nothing to destroy lets an exception through, and a `noexcept` function
terminates it ([except.spec]). A destructor that may throw while other objects end is refused,
and the error points at that call.
[#1929](https://github.com/yrashk/ycxx/issues/1929) · [#1931](https://github.com/yrashk/ycxx/issues/1931) ·
[#2162](https://github.com/yrashk/ycxx/issues/2162) · [#1938](https://github.com/yrashk/ycxx/issues/1938)

## Runtime casts with borrowed objects on Linux

`dynamic_cast<cv void*>(p)` accepts a pointer to an admitted peer-owned polymorphic root. The
cast preserves the pointee's qualifiers, returns null for a null operand, and recovers the
most-derived address from a live subobject.

On Linux x86-64, `dynamic_cast<D*>(p)` also supports these shapes:

- A fieldless root `B` and its fieldless derived class `D` with one public nonvirtual base `B`.
  Each class declares one public virtual `int` member with no arguments, and `D` overrides that
  member. The hosted C++ peer defines both key functions and links the consumer with their RTTI
  and the cast runtime.
- A keyless `B` with one public pure `int f()` and a `D` with its public override and one public
  `int` field. The consumer emits weak base RTTI, and the hosted peer supplies the derived key,
  its RTTI, and the cast runtime.

[#294](https://github.com/yrashk/ycxx/issues/294) · [#930](https://github.com/yrashk/ycxx/issues/930)

## Virtual tables and RTTI emission

### Key definitions

On Linux x86-64 and arm64 macOS, a translation unit with the key definition emits the vtable and
RTTI for an ordinary root with one public integral field and two fixed integer virtual
signatures. A peer supplies the second virtual.

Both targets also support ordinary automatic default initialization (`Root root;`) for that shape
with an implicit default constructor, a trivial destructor and no field initializer. The local
object's vptr uses the same table whether the key definition is in this translation unit or a
peer.

A plain automatic derived object can also use a table from the same unit or a peer when its
public abstract base has one pure `int f()` and the derived class has one public `int` field and
one override. The unit defining the override out of class emits the derived table and both RTTI
descriptors. The caller can bind the base reference and expose it to the peer.

On macOS the base class's RTTI follows Apple's arm64 convention for non-unique type names.
[#309](https://github.com/yrashk/ycxx/issues/309) · [#650](https://github.com/yrashk/ycxx/issues/650)

### Virtual destructors

Both targets emit all three virtual destructor entries for a fieldless, baseless root when a peer
defines its earlier key function. Complete and base destruction restore the root's vptr before
calling the nonthrowing observer. The deleting entry then uses global sized `operator delete`.
[#136](https://github.com/yrashk/ycxx/issues/136)

On Linux x86-64, an empty out-of-line virtual destructor can own the derived table and RTTI for a
class with one public nonvirtual base and no added fields. The base has one pointer field and a
peer-owned virtual destructor and RTTI. This is the shape of libycxx's fundamental `type_info`
configure probe. [#999](https://github.com/yrashk/ycxx/issues/999)
