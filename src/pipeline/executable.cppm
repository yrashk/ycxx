// Linking a program (#43) through ycxx's linkers. x86-64 Linux produces an ELF executable
// or a leaf shared library (#391), AArch64 Linux a static ELF executable (#1991); hosted
// executables of both come from the hosted linker (`ycxx.link.elf.hosted`).
// arm64 macOS produces a signed Mach-O executable or a freestanding leaf dylib (#393).
// Executable imports use the SDK's `usr/lib/libSystem.B.tbd` and explicit leaf dylibs (#392).
// The SDK is `$SDKROOT`, else what `xcrun --show-sdk-path` prints, else the Command Line Tools'
// SDK. The SDK is located and its export list read once per process.
//
// `link(P)` is the engine query over a program's translation units and disk inputs. Static
// archive links follow operand order: GNU archives in x86-64 Linux links, Darwin archives in
// arm64 macOS links (#842). The SDK is read outside the engine, once per process,
// as configuration the daemon's file table will provide (#97).
module;
#include <errno.h>
#include <stdio.h>
export module ycxx.pipeline:executable;

import std;
import ycxx.ast;
import ycxx.diagnostics;
import ycxx.engine;
import ycxx.hash;
import ycxx.obj.elf;
import ycxx.obj.wasm;
export import ycxx.link;
export import ycxx.link.elf;
export import ycxx.link.elf.hosted;
export import ycxx.link.wasm;
import :back;
import :tuning;
import :front;
import :policies;
import :policy_objects;
import :module_interface;
import :module_providers;

export namespace ycxx::pipeline {

// The SDK directory, if one is found.
const std::optional<std::filesystem::path>& sdk_path();

// The names libSystem exports, from the SDK; without an SDK, none is known and any name is
// accepted (the loader then reports a missing one).
const link::dylib& libsystem();

struct DarwinDylibInput {
  std::string path;
  link::dylib library;
  Fp128 contents;
};

// The executable's bytes, or the linker's errors. `identifier` names the Mach-O code signature.
// Linux uses the pipeline's startup with `main`, or a static executable can define `_start`.
std::expected<std::vector<std::uint8_t>, std::vector<link::error>> link_executable(
    std::span<const obj::object> objects, std::string identifier, const link::elf::dynamic_options* dynamic = nullptr,
    std::span<const DarwinDylibInput> darwin_dylibs = {}, const link::wasm::options* wasm_options = nullptr);

// Writes bytes to `path`, replacing a regular file or a symbolic link, and makes a new file
// executable when `executable` is set. A staging file can report the intended destination instead.
std::optional<std::string> write_file(const std::filesystem::path& path, std::span<const std::uint8_t> bytes,
                                      bool executable, std::string_view destination = {});

// A program, numbered by the driver.
struct ProgramId {
  std::uint32_t n = 0;
  bool operator==(const ProgramId&) const = default;
};
// A program in engine traces (#245): its output's name, once a session has named it.
void trace_describe(std::string& out, ProgramId p);
// Synthesizes a minimal WebAssembly 64-bit reactor startup object exporting `_initialize`,
// calling `__wasm_call_ctors` once with a double-initialization trap guard.
obj::object wasm_reactor_startup(bool is_wasm64);
obj::object wasm64_reactor_startup();
// Minimal clean-room glibc CRT startup ELF64 object (`_start` -> `__libc_start_main`)
// for zero-sysroot dynamic Linux cross-links (#3700).
std::string linux_glibc_startup_elf(bool is_aarch64);

struct LinkOperand {
  enum class Kind : std::uint8_t { source, object, archive, darwin_runtime_archive, wasm_runtime_archive };
  Kind kind;
  std::size_t index;  // into the corresponding input vector
};

struct ArchiveLinkInputs {
  obj::target target;
  std::vector<LinkOperand> operands;
  std::vector<obj::archive::input> archives;
  std::vector<std::string> undefined = {};  // names referenced from the start (Darwin and WebAssembly)
};

// A hosted Linux link (#390, #1991): every operand in link order. A source operand names the
// translation unit at `index` in `tus`; any other operand is the snapshot at `index` in `files`
// (the target CRT objects, archives, shared objects and the C++ runtime around the user's
// operands, with linker scripts already expanded).
struct HostedLinuxOperand {
  bool source = false;
  std::size_t index = 0;
};
struct HostedLinuxInputs {
  std::vector<HostedLinuxOperand> operands;
  std::vector<link::elf::hosted::input> files;
  link::elf::hosted::options options;
};

// Ordinarily, translation units precede disk objects. Archive links carry a positional manifest
// of all operands and the archive snapshots. Linux dynamic links carry their target interpreter
// and ordered shared inputs. `identifier` names the Mach-O code signature. A shared SONAME
// requests Linux shared output with no executable startup. A dylib install name requests leaf
// Darwin shared output. Darwin executable links carry the ordered dylib snapshots.
struct ProgramInputs {
  std::vector<TuId> tus;
  std::vector<obj::object> objects;
  std::string identifier;
  std::optional<link::elf::dynamic_options> dynamic = std::nullopt;
  std::optional<ArchiveLinkInputs> archive_link = std::nullopt;
  bool check_policies = false;
  std::optional<std::string> shared_soname = std::nullopt;
  OptimizationMode optimization = OptimizationMode::none;
  std::optional<std::string> dylib_install_name = std::nullopt;
  std::vector<DarwinDylibInput> darwin_dylibs = {};
  std::optional<HostedLinuxInputs> hosted_linux = std::nullopt;
  std::optional<link::wasm::options> wasm_options = std::nullopt;
  TuningId tuning{};
  std::vector<ModuleArtifactInput> module_artifacts{};
};

EffectVerification effect_link_verification(const ProgramInputs& in);
Message unsupported_policy_link_diagnostic(const ProgramInputs& in);
struct [[=engine::input{engine::Durability::low}]] ProgramIn {
  using Key = ProgramId;
  using Value = ProgramInputs;
};

struct Linked {
  std::vector<std::uint8_t> image;  // empty when there are errors
  std::vector<std::string> errors;
  std::vector<Message> diagnostics{};
};
struct Link {
  using Key = ProgramId;
  using Value = Linked;
  static engine::query_task<Value> run(engine::Ctx& cx, ProgramId p);
  static std::string errors(const Value& v) {  // for traces (#245)
    std::string out;
    for (const std::string& e : v.errors)
      Message{.offset = std::nullopt, .text = e, .where = {}}.append_trace_error(out, nullptr);
    for (const Message& m : v.diagnostics) m.append_trace_error(out, nullptr);
    return out;
  }
};

}  // namespace ycxx::pipeline

namespace ycxx::pipeline {

namespace {

std::string_view unsupported_policy_link_mode(const ProgramInputs& in) {
  if (in.hosted_linux) return "hosted Linux links";
  if (in.wasm_options) return "WebAssembly links";
  if (in.shared_soname || in.dylib_install_name) return "shared-library output";
  if (in.dynamic || !in.darwin_dylibs.empty()) return "links with dynamic library inputs";
  if (const auto& archive = in.archive_link) {
    if (std::ranges::contains(archive->operands, LinkOperand::Kind::archive, &LinkOperand::kind))
      return "explicit archive inputs";
    if (archive->target != obj::target::aarch64_macos) return "archive links on this target";
  }
  return {};
}

}  // namespace

EffectVerification effect_link_verification(const ProgramInputs& in) {
  if (!unsupported_policy_link_mode(in).empty()) return EffectVerification::unavailable;
  return in.objects.empty() ? EffectVerification::complete_sources : EffectVerification::deferred_objects;
}

Message unsupported_policy_link_diagnostic(const ProgramInputs& in) {
  return {.offset = std::nullopt,
          .text = std::format("checked policy verification is unavailable for {}", unsupported_policy_link_mode(in)),
          .where = "ycxx", .notes = {{"checked links accept source files or ordinary objects in a supported link mode"}},
          .code = "policy.link.unsupported_mode"};
}

// The first line a command prints, if it succeeds.
std::optional<std::string> first_line_of(const char* command) {
  FILE* p = ::popen(command, "r");
  if (!p) return std::nullopt;
  std::array<char, 4096> buf{};
  std::string line;
  if (::fgets(buf.data(), int(buf.size()), p)) line = buf.data();
  int status = ::pclose(p);
  while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
  if (status != 0 || line.empty()) return std::nullopt;
  return line;
}

const std::optional<std::filesystem::path>& sdk_path() {
  static const std::optional<std::filesystem::path> sdk = []() -> std::optional<std::filesystem::path> {
    if (const char* env = std::getenv("SDKROOT"); env && *env) return std::filesystem::path(env);
    if (auto p = first_line_of("xcrun --show-sdk-path 2>/dev/null")) return std::filesystem::path(*p);
    std::filesystem::path clt = "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk";
    std::error_code ec;
    if (std::filesystem::is_directory(clt, ec)) return clt;
    return std::nullopt;
  }();
  return sdk;
}

const link::dylib& libsystem() {
  static const link::dylib lib = [] {
    if (const auto& sdk = sdk_path()) {
      std::ifstream in(*sdk / "usr/lib/libSystem.B.tbd", std::ios::binary);
      if (in) {
        std::string text{std::istreambuf_iterator<char>(in), {}};
        return link::libsystem(link::tbd_exports(text));
      }
    }
    return link::libsystem();
  }();
  return lib;
}

namespace {

bool defines_global(const obj::symbol& symbol) {
  return symbol.defined() && (symbol.bind == obj::binding::global || symbol.bind == obj::binding::hidden);
}

bool defines_symbol(const obj::object& object, std::string_view name) {
  return std::ranges::any_of(object.symbols, [&](const obj::symbol& symbol) {
    return defines_global(symbol) && symbol.name_view() == name;
  });
}

// The parser checks the ordinary C++ main. An asm label can give another function that symbol.
bool has_valid_linux_main(const TranslationUnit& tu, ast::Interners& in) {
  for (const Entity& entity : tu.entities) {
    if (entity.asm_label != "main" || entity.linkage == ast::Linkage::internal) continue;
    const auto def = std::ranges::find(tu.functions, entity.id, &FunctionDef::entity);
    if (def == tu.functions.end()) continue;
    const ast::QualType type = in.canonical(def->body.deduced ? def->body.deduced_type : def->decl.type);
    if (!in.types.is<ast::TFunction>(type) || def->this_type) return false;
    const auto f = in.types.get<ast::TFunction>(type);
    if (f.variadic || in.canonical(f.ret) != ast::builtin(in, ast::Builtin::int_)) return false;
    const auto params = in.seqs.elements(f.params);
    if (params.empty()) return true;
    const auto charpp = ast::pointer_to(in, ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_)));
    return params.size() == 2 && params[0] == ast::builtin(in, ast::Builtin::int_) && params[1] == charpp;
  }
  return true;
}

// The Itanium C++ ABI runtime a freestanding Linux startup supplies (#400, #655): each name the
// objects reference and neither they nor a supplied library define. `__cxa_atexit` (§3.3.5)
// records a destructor and its object in a table, and the startup calls them, the last first,
// once main returns and before the exit system call ([basic.start.term]). An executable's
// `__dso_handle` is a hidden variable; there is one module, so the table ignores it. The guard
// functions (§3.3.3) are single-threaded: a freestanding program has no runtime threads.
enum class abi_name : std::uint8_t { atexit, dso_handle, guard_acquire, guard_release, guard_abort, count };
constexpr std::array<std::string_view, std::to_underlying(abi_name::count)> abi_names{
    "__cxa_atexit", "__dso_handle", "__cxa_guard_acquire", "__cxa_guard_release", "__cxa_guard_abort"};
using AbiNames = std::bitset<std::to_underlying(abi_name::count)>;

// Registrations past this many fail: `__cxa_atexit` returns -1, and that destructor never runs.
// The table is zero-filled, so the pages no registration reaches cost nothing.
constexpr std::uint32_t atexit_capacity = std::uint32_t{1} << 15;

// The names `objects` reference that the startup must define.
AbiNames abi_names_to_define(std::span<const obj::object> objects, const link::elf::dynamic_options* dynamic) {
  AbiNames referenced, defined;
  const auto index = [](std::string_view name) -> std::optional<std::size_t> {
    const auto it = std::ranges::find(abi_names, name);
    return it == abi_names.end() ? std::nullopt : std::optional(std::size_t(it - abi_names.begin()));
  };
  for (const auto& object : objects)
    for (const auto& symbol : object.symbols)
      if (const auto i = index(symbol.name_view())) {
        if (defines_global(symbol)) defined.set(*i);
        else if (!symbol.defined()) referenced.set(*i);
      }
  if (dynamic)
    for (const auto& library : dynamic->libraries)
      for (const auto& e : library.exports)
        if (const auto i = index(e.name)) defined.set(*i);
  return referenced & ~defined;
}

// The data the names need: `__dso_handle`, and the table, a count followed by {function,
// argument} pairs, whose local symbol this returns when `__cxa_atexit` is defined.
std::optional<std::uint32_t> add_abi_data(obj::object& startup, AbiNames abi) {
  const bool atexit = abi.test(std::to_underlying(abi_name::atexit));
  if (!atexit && !abi.test(std::to_underlying(abi_name::dso_handle))) return std::nullopt;
  const auto bss = startup.add_section(obj::standard_section::bss);
  startup.sections[bss].align(3);
  if (abi.test(std::to_underlying(abi_name::dso_handle))) {
    startup.define("__dso_handle", obj::binding::hidden, bss);
    startup.sections[bss].reserve_zerofill(8);
  }
  if (!atexit) return std::nullopt;
  const auto table = startup.define("__ycxx_atexit_table", obj::binding::local, bss);
  startup.sections[bss].reserve_zerofill(8 + 16 * std::uint64_t{atexit_capacity});
  return table;
}

// A function the startup defines, aligned in its code. They are global, so a supplied library
// that imports one binds to the executable's.
void define_abi_function(obj::object& startup, std::uint32_t text, abi_name name) {
  startup.sections[text].align(4);
  startup.define(std::string(abi_names[std::to_underlying(name)]), obj::binding::global, text);
}

obj::object linux_startup(std::int64_t init_array_size, bool dynamic, AbiNames abi) {
  obj::object startup;
  startup.name = "<ycxx Linux startup>";
  startup.arch = obj::target::x86_64_linux;
  const auto text = startup.add_section(obj::standard_section::text);
  std::optional<std::uint32_t> init_end;
  if (init_array_size != 0) {
    const auto marker = startup.add_section(obj::standard_section::init_array);
    init_end = startup.define("__ycxx_init_array_end", obj::binding::local, marker);
  }
  const auto table = add_abi_data(startup, abi);
  startup.define("_start", obj::binding::hidden, text);
  auto& code = startup.sections[text];
  // The AMD64 psABI initial stack has 16-byte alignment, then argc and argv at offsets 0 and 8.
  // Leave %rsp in place so every call meets the System V function-entry alignment rule.
  code.emit(std::array<std::uint8_t, 2>{0x31, 0xed});  // xor ebp, ebp
  if (dynamic) {
    // The AMD64 psABI passes the loader's termination callback in RDX. Keep it across calls.
    code.emit(std::array<std::uint8_t, 3>{0x49, 0x89, 0xd6});  // mov r14, rdx
  }
  if (init_end) {
    // The table is contiguous and this object's empty .init_array marks its end. R12 and R13
    // are callee-saved, so callbacks preserve the cursor and end address.
    code.emit(std::array<std::uint8_t, 7>{0x4c, 0x8d, 0x25, 0, 0, 0, 0});  // lea r12, [rip + begin]
    code.relocate(obj::reloc_kind::x86_64_pc32, *init_end, -4 - init_array_size);
    code.emit(std::array<std::uint8_t, 7>{0x4c, 0x8d, 0x2d, 0, 0, 0, 0});  // lea r13, [rip + end]
    code.relocate(obj::reloc_kind::x86_64_pc32, *init_end, -4);
    code.emit(std::array<std::uint8_t, 15>{
        0x4d, 0x39, 0xec,        // loop: cmp r12, r13
        0x74, 10,                // je done
        0x41, 0xff, 0x14, 0x24,  // call [r12]
        0x49, 0x83, 0xc4, 8,    // add r12, 8
        0xeb, 0xf1});            // jmp loop
  }
  // Initializers may clobber argument registers. Set them just before calling main(argc, argv, envp).
  code.emit(std::array<std::uint8_t, 20>{
      0x8b, 0x3c, 0x24,              // mov edi, [rsp]          (argc)
      0x48, 0x8d, 0x74, 0x24, 8,     // lea rsi, [rsp + 8]      (argv)
      0x89, 0xf8,                    // mov eax, edi            (zero-extend argc)
      0x48, 0x8d, 0x54, 0xc6, 8,     // lea rdx, [rsi + rax*8 + 8] (envp)
      0xe8, 0, 0, 0, 0});            // call main
  code.relocate(obj::reloc_kind::x86_64_plt32, startup.reference("main"), -4);
  // The destructors and the callback take main's result from no register: keep it in a
  // callee-saved one.
  if (dynamic || table) code.emit(std::array<std::uint8_t, 3>{0x41, 0x89, 0xc4});  // mov r12d, eax
  if (table) {
    // Call the last registration first, until none is left. A destructor may register another,
    // which then runs next.
    code.emit(std::array<std::uint8_t, 7>{0x4c, 0x8d, 0x2d, 0, 0, 0, 0});  // lea r13, [rip + table]
    code.relocate(obj::reloc_kind::x86_64_pc32, *table, -4);
    code.emit(std::array<std::uint8_t, 32>{
        0x49, 0x8b, 0x45, 0,           // loop: mov rax, [r13]
        0x48, 0x85, 0xc0,              // test rax, rax
        0x74, 23,                      // jz done
        0x48, 0xff, 0xc8,              // dec rax
        0x49, 0x89, 0x45, 0,           // mov [r13], rax
        0x48, 0xc1, 0xe0, 4,           // shl rax, 4
        0x49, 0x8b, 0x7c, 0x05, 16,    // mov rdi, [r13 + rax + 16]: the argument
        0x41, 0xff, 0x54, 0x05, 8,     // call [r13 + rax + 8]: the function
        0xeb, 0xe0});                  // jmp loop
  }
  if (dynamic) {
    // The loader's callback takes no arguments.
    code.emit(std::array<std::uint8_t, 8>{
        0x4d, 0x85, 0xf6,   // done: test r14, r14
        0x74, 3,            // jz exit
        0x41, 0xff, 0xd6}); // call r14
  }
  if (dynamic || table) code.emit(std::array<std::uint8_t, 3>{0x44, 0x89, 0xe7});  // exit: mov edi, r12d
  else code.emit(std::array<std::uint8_t, 2>{0x89, 0xc7});                          // mov edi, eax
  code.emit(std::array<std::uint8_t, 7>{
      0xb8, 231, 0, 0, 0,  // mov eax, 231 (Linux exit_group)
      0x0f, 0x05});        // syscall
  if (table) {
    // int __cxa_atexit(void (*f)(void*) in rdi, void* p in rsi, void* d in rdx).
    define_abi_function(startup, text, abi_name::atexit);
    code.emit(std::array<std::uint8_t, 7>{0x48, 0x8d, 0x05, 0, 0, 0, 0});  // lea rax, [rip + table]
    code.relocate(obj::reloc_kind::x86_64_pc32, *table, -4);
    code.emit(std::array<std::uint8_t, 6>{0x48, 0x8b, 0x08, 0x48, 0x81, 0xf9});  // mov rcx, [rax]; cmp rcx, imm32
    code.emit32(atexit_capacity);
    code.emit(std::array<std::uint8_t, 32>{
        0x73, 24,                    // jae full
        0x48, 0x8d, 0x51, 1,         // lea rdx, [rcx + 1]
        0x48, 0x89, 0x10,            // mov [rax], rdx
        0x48, 0xc1, 0xe1, 4,         // shl rcx, 4
        0x48, 0x89, 0x7c, 0x08, 8,   // mov [rax + rcx + 8], rdi
        0x48, 0x89, 0x74, 0x08, 16,  // mov [rax + rcx + 16], rsi
        0x31, 0xc0,                  // xor eax, eax
        0xc3,                        // ret
        0xb8, 0xff, 0xff, 0xff, 0xff,  // full: mov eax, -1
        0xc3});                      // ret
  }
  if (abi.test(std::to_underlying(abi_name::guard_acquire))) {
    // int __cxa_guard_acquire(guard* g in rdi): whether to initialize, while the first byte is 0.
    define_abi_function(startup, text, abi_name::guard_acquire);
    code.emit(std::array<std::uint8_t, 9>{
        0x31, 0xc0,        // xor eax, eax
        0x80, 0x3f, 0,     // cmp byte [rdi], 0
        0x0f, 0x94, 0xc0,  // sete al
        0xc3});            // ret
  }
  if (abi.test(std::to_underlying(abi_name::guard_release))) {
    // void __cxa_guard_release(guard* g in rdi): the first byte records the initialization.
    define_abi_function(startup, text, abi_name::guard_release);
    code.emit(std::array<std::uint8_t, 4>{0xc6, 0x07, 1, 0xc3});  // mov byte [rdi], 1; ret
  }
  if (abi.test(std::to_underlying(abi_name::guard_abort))) {
    // void __cxa_guard_abort(guard* g): the guard stays uninitialized.
    define_abi_function(startup, text, abi_name::guard_abort);
    code.emit(std::array<std::uint8_t, 1>{0xc3});  // ret
  }
  return startup;
}

// The AArch64 counterpart. The Linux initial stack holds argc at sp and argv after it (the ELF
// auxiliary vector layout the kernel builds), and sp is 16-byte aligned. x19 to x23 are
// callee-saved (AAPCS64 §6.1.1), so the initializers and main preserve the saved stack pointer,
// the table cursor, and in a dynamic executable the loader's termination callback, which the
// loader passes in x0, and main's result. The instruction words are from the Arm ARM's encodings.
obj::object aarch64_linux_startup(std::int64_t init_array_size, bool dynamic, AbiNames abi) {
  obj::object startup;
  startup.name = "<ycxx Linux startup>";
  startup.arch = obj::target::aarch64_linux;
  const auto text = startup.add_section(obj::standard_section::text);
  std::optional<std::uint32_t> init_end;
  if (init_array_size != 0) {
    const auto marker = startup.add_section(obj::standard_section::init_array);
    init_end = startup.define("__ycxx_init_array_end", obj::binding::local, marker);
  }
  const auto table = add_abi_data(startup, abi);
  startup.define("_start", obj::binding::hidden, text);
  auto& code = startup.sections[text];
  if (dynamic) code.emit32(0xaa0003f6);  // mov x22, x0: the termination callback, or zero
  code.emit32(0xaa1f03fd);  // mov x29, xzr: the outermost frame record
  code.emit32(0xaa1f03fe);  // mov x30, xzr
  code.emit32(0x910003f3);  // mov x19, sp
  if (init_end) {
    // The table is contiguous and this object's empty .init_array marks its end.
    code.emit32(0x90000014);  // adrp x20, begin
    code.relocate(obj::reloc_kind::page21, *init_end, -init_array_size);
    code.emit32(0x91000294);  // add x20, x20, :lo12:begin
    code.relocate(obj::reloc_kind::pageoff12, *init_end, -init_array_size);
    code.emit32(0x90000015);  // adrp x21, end
    code.relocate(obj::reloc_kind::page21, *init_end);
    code.emit32(0x910002b5);  // add x21, x21, :lo12:end
    code.relocate(obj::reloc_kind::pageoff12, *init_end);
    code.emit32(0xeb15029f);  // loop: cmp x20, x21
    code.emit32(0x54000080);  // b.eq done (+16)
    code.emit32(0xf8408690);  // ldr x16, [x20], #8
    code.emit32(0xd63f0200);  // blr x16
    code.emit32(0x17fffffc);  // b loop (-16)
  }
  // Initializers may clobber argument registers. Set them just before calling main(argc, argv, envp).
  code.emit32(0xb9400260);  // done: ldr w0, [x19]: argc
  code.emit32(0x91002261);  // add x1, x19, #8: argv
  code.emit32(0x8b000c22);  // add x2, x1, x0, lsl #3
  code.emit32(0x91002042);  // add x2, x2, #8: envp
  code.emit32(0x94000000);  // bl main
  code.relocate(obj::reloc_kind::branch26, startup.reference("main"));
  if (dynamic || table) code.emit32(0x2a0003f7);  // mov w23, w0
  if (table) {
    // Call the last registration first, until none is left. A destructor may register another,
    // which then runs next. The table cursor is done with x20.
    code.emit32(0x90000014);  // adrp x20, table
    code.relocate(obj::reloc_kind::page21, *table);
    code.emit32(0x91000294);  // add x20, x20, :lo12:table
    code.relocate(obj::reloc_kind::pageoff12, *table);
    code.emit32(0xf9400289);  // loop: ldr x9, [x20]
    code.emit32(0xb40000e9);  // cbz x9, done (+28)
    code.emit32(0xd1000529);  // sub x9, x9, #1
    code.emit32(0xf9000289);  // str x9, [x20]
    code.emit32(0x8b09128a);  // add x10, x20, x9, lsl #4
    code.emit32(0xa9408150);  // ldp x16, x0, [x10, #8]: the function and its argument
    code.emit32(0xd63f0200);  // blr x16
    code.emit32(0x17fffff9);  // b loop (-28)
  }
  if (dynamic) {
    code.emit32(0xb4000056);  // done: cbz x22, exit (+8)
    code.emit32(0xd63f02c0);  // blr x22
  }
  if (dynamic || table) code.emit32(0x2a1703e0);  // exit: mov w0, w23
  code.emit32(0xd2800bc8);  // mov x8, #94 (Linux exit_group); main's result is in w0
  code.emit32(0xd4000001);  // svc #0
  if (table) {
    // int __cxa_atexit(void (*f)(void*) in x0, void* p in x1, void* d in x2).
    define_abi_function(startup, text, abi_name::atexit);
    code.emit32(0x90000009);  // adrp x9, table
    code.relocate(obj::reloc_kind::page21, *table);
    code.emit32(0x91000129);  // add x9, x9, :lo12:table
    code.relocate(obj::reloc_kind::pageoff12, *table);
    code.emit32(0xf940012a);  // ldr x10, [x9]: the count
    code.emit32(0xd280000d | (atexit_capacity & 0xffff) << 5);        // movz x13, #capacity
    code.emit32(0xf2a0000d | (atexit_capacity >> 16 & 0xffff) << 5);  // movk x13, #capacity >> 16, lsl #16
    code.emit32(0xeb0d015f);  // cmp x10, x13
    code.emit32(0x540000e2);  // b.hs full (+28)
    code.emit32(0x9100054b);  // add x11, x10, #1
    code.emit32(0xf900012b);  // str x11, [x9]
    code.emit32(0x8b0a112c);  // add x12, x9, x10, lsl #4
    code.emit32(0xa9008580);  // stp x0, x1, [x12, #8]
    code.emit32(0x52800000);  // mov w0, #0
    code.emit32(0xd65f03c0);  // ret
    code.emit32(0x12800000);  // full: mov w0, #-1
    code.emit32(0xd65f03c0);  // ret
  }
  if (abi.test(std::to_underlying(abi_name::guard_acquire))) {
    // int __cxa_guard_acquire(guard* g in x0): whether to initialize, while the first byte is 0.
    define_abi_function(startup, text, abi_name::guard_acquire);
    code.emit32(0x39400008);  // ldrb w8, [x0]
    code.emit32(0x7100011f);  // cmp w8, #0
    code.emit32(0x1a9f17e0);  // cset w0, eq
    code.emit32(0xd65f03c0);  // ret
  }
  if (abi.test(std::to_underlying(abi_name::guard_release))) {
    // void __cxa_guard_release(guard* g in x0): the first byte records the initialization.
    define_abi_function(startup, text, abi_name::guard_release);
    code.emit32(0x52800028);  // mov w8, #1
    code.emit32(0x39000008);  // strb w8, [x0]
    code.emit32(0xd65f03c0);  // ret
  }
  if (abi.test(std::to_underlying(abi_name::guard_abort))) {
    // void __cxa_guard_abort(guard* g): the guard stays uninitialized.
    define_abi_function(startup, text, abi_name::guard_abort);
    code.emit32(0xd65f03c0);  // ret
  }
  return startup;
}

std::expected<std::vector<std::uint8_t>, std::vector<link::error>> link_linux_executable(
    std::span<const obj::object> objects, const link::elf::dynamic_options* dynamic) {
  const bool aarch64 = !objects.empty() && objects.front().arch == obj::target::aarch64_linux;
  const auto link_elf = [&](std::string_view entry, std::optional<obj::object> startup = std::nullopt) {
    return link::elf::link_with_details(objects, entry, dynamic, std::move(startup)).transform_error([](link::error error) {
      return std::vector<link::error>{std::move(error)};
    });
  };
  const obj::symbol* main = nullptr;
  const obj::object* main_object = nullptr;
  bool custom_start = false;
  std::uint64_t init_array_size = 0;
  // The begin relocation also subtracts four bytes for PC32's instruction-relative displacement.
  constexpr std::uint64_t init_array_limit = std::numeric_limits<std::int64_t>::max() - 4;
  for (const auto& object : objects) {
    for (const auto& s : object.sections) {
      if (!s.is_init_array()) continue;
      if (s.size() > init_array_limit - init_array_size)
        return std::unexpected(std::vector<link::error>{{"ELF .init_array exceeds the startup address limit"}});
      init_array_size += s.size();
    }
    for (const auto& symbol : object.symbols) {
      if (!defines_global(symbol)) continue;
      const auto name = symbol.name_view();
      if (name == "_start") custom_start = true;
      // Match the static linker's choice of the first weak definition or the strong definition.
      if (name == "main" && (!main || (main->weak && !symbol.weak))) {
        main = &symbol;
        main_object = &object;
      }
    }
  }
  if (custom_start) {
    if (dynamic)
      return std::unexpected(std::vector<link::error>{{"a custom '_start' is unsupported for dynamic ELF linking"}});
    if (init_array_size != 0)
      return std::unexpected(std::vector<link::error>{{"a custom '_start' with a nonempty ELF .init_array is unsupported"}});
    return link_elf("_start");
  }

  // Let the ELF linker diagnose missing or invalid definitions, along with any other input errors.
  if (!main || *main->section >= main_object->sections.size()) return link_elf("main");
  const auto& section = main_object->sections[*main->section];
  if (section.segment != "__TEXT" || section.name != "__text" || main->offset >= section.size())
    return link_elf("main");

  // The object model only describes the code symbol. The source caller checks main's type.
  const AbiNames abi = abi_names_to_define(objects, dynamic);
  if (aarch64)
    return link_elf("_start", aarch64_linux_startup(static_cast<std::int64_t>(init_array_size), dynamic != nullptr, abi));
  return link_elf("_start", linux_startup(static_cast<std::int64_t>(init_array_size), dynamic != nullptr, abi));
}

}  // namespace

constexpr std::string_view cxxabi_install_name = "/usr/lib/libc++abi.dylib";

// /usr/lib/libc++abi.dylib, the C++ ABI runtime (`__cxa_guard_acquire`, Itanium C++ ABI §3.3.3),
// with its exports from the SDK's stub; none without one.
const std::optional<link::dylib>& libcxxabi() {
  static const std::optional<link::dylib> lib = []() -> std::optional<link::dylib> {
    if (const auto& sdk = sdk_path()) {
      std::ifstream in(*sdk / "usr/lib/libc++abi.tbd", std::ios::binary);
      if (in) {
        std::string text{std::istreambuf_iterator<char>(in), {}};
        return link::dylib{std::string(cxxabi_install_name), link::tbd_exports(text), 0x08981b00, 0x00010000};  // 2200.27, 1.0
      }
    }
    return std::nullopt;
  }();
  return lib;
}

std::expected<std::vector<std::uint8_t>, std::vector<link::error>> link_executable(
    std::span<const obj::object> objects, std::string identifier, const link::elf::dynamic_options* dynamic,
    std::span<const DarwinDylibInput> darwin_dylibs, const link::wasm::options* wasm_options) {
  if (objects.empty() && wasm_options)
    return std::unexpected(std::vector<link::error>{{"no WebAssembly input objects"}});
  const auto target = objects.empty() ? (dynamic ? obj::target::x86_64_linux : obj::target::aarch64_macos)
                                      : objects.front().arch;
  for (const auto& object : objects) {
    if (object.arch != obj::target::aarch64_macos && !obj::is_elf(object.arch) && !obj::is_wasm(object.arch))
      return std::unexpected(std::vector<link::error>{{std::format("{}: unsupported executable object target", object.name)}});
    if (object.arch != target) {
      if (obj::is_wasm(target) || obj::is_wasm(object.arch))
        return std::unexpected(std::vector<link::error>{{
            std::format("{}: cannot mix objects of WebAssembly and other targets or pointer widths", object.name)}});
      return std::unexpected(std::vector<link::error>{{
          std::format("{}: cannot mix objects of arm64 Mach-O, x86-64 Linux and AArch64 Linux", object.name)}});
    }
  }
  if (obj::is_elf(target)) {
    if (!darwin_dylibs.empty())
      return std::unexpected(std::vector<link::error>{{"Mach-O dylib inputs require an arm64 Darwin executable link"}});
    if (std::ranges::none_of(objects, [](const obj::object& o) { return !o.comdat_groups.empty(); }))
      return link_linux_executable(objects, dynamic);
    std::vector<obj::object> selected(objects.begin(), objects.end());
    if (auto selection = link::elf::select_comdat_groups(selected, dynamic != nullptr); !selection)
      return std::unexpected(std::vector<link::error>{{std::move(selection.error())}});
    return link_linux_executable(selected, dynamic);
  }
  if (obj::is_wasm(target)) {
    if (dynamic) return std::unexpected(std::vector<link::error>{{"dynamic ELF options require Linux objects"}});
    if (!darwin_dylibs.empty())
      return std::unexpected(std::vector<link::error>{{"Mach-O dylib inputs require an arm64 Darwin executable link"}});
    return link::wasm::link_with_diagnostics(objects, wasm_options ? *wasm_options : link::wasm::options{}).transform_error(
        [](link::error failure) { return std::vector<link::error>{std::move(failure)}; });
  }
  if (dynamic) return std::unexpected(std::vector<link::error>{{"dynamic ELF options require Linux objects"}});

  link::options opts;
  opts.dylibs = {libsystem()};
  if (!darwin_dylibs.empty()) {
    // The SDK-less fallback accepts all names in ordinary executable links. With explicit
    // providers it must leave their exports and missing names to normal symbol resolution.
    if (!opts.dylibs.front().exports) opts.dylibs.front().exports.emplace();
    opts.dylibs.reserve(darwin_dylibs.size() + 2);
    std::set<std::string_view> install_names{opts.dylibs.front().install_name, cxxabi_install_name};
    for (const auto& input : darwin_dylibs) {
      if (!install_names.insert(input.library.install_name).second)
        return std::unexpected(std::vector<link::error>{{std::format(
            "{}: duplicate Mach-O dylib install name '{}'", input.path, input.library.install_name)}});
      opts.dylibs.push_back(input.library);
    }
  }
  // libc++abi when the objects need a name only it exports.
  const auto& abi = libcxxabi();
  if (abi && opts.dylibs.front().exports && std::ranges::any_of(objects, [&](const obj::object& o) {
        return std::ranges::any_of(o.symbols, [&](const obj::symbol& s) {
          return !s.defined() && abi->exports->contains(s.name_view()) &&
                 std::ranges::none_of(opts.dylibs, [&](const link::dylib& lib) {
                   return !lib.exports || lib.exports->contains(s.name_view());
                 });
        });
      }))
    opts.dylibs.push_back(*abi);
  opts.identifier = std::move(identifier);
  return link::link(objects, opts);
}

std::optional<std::string> write_file(const std::filesystem::path& path, std::span<const std::uint8_t> bytes,
                                      bool executable, std::string_view destination) {
  // A new file, not the old one rewritten: the kernel caches a signed executable's pages by
  // vnode, and rewriting one in place makes the next run of it fail its signature check. Only a
  // regular file or a symbolic link is replaced; a directory is an error, and anything else (a
  // device such as /dev/null, a pipe) is written to as it is.
  std::error_code ec;
  const auto shown = destination.empty() ? std::string_view(path.native()) : destination;
  const auto with_reason = [](std::string text, int reason) {
    if (reason != 0) text += ": " + std::generic_category().message(reason);
    return text;
  };
  auto st = std::filesystem::symlink_status(path, ec);
  if (st.type() == std::filesystem::file_type::directory)
    return std::format("cannot write '{}': it is a directory", shown);
  bool regular = st.type() == std::filesystem::file_type::regular || st.type() == std::filesystem::file_type::symlink ||
                 st.type() == std::filesystem::file_type::not_found;
  if (st.type() == std::filesystem::file_type::regular || st.type() == std::filesystem::file_type::symlink) {
    std::filesystem::remove(path, ec);
    if (ec) return std::format("cannot replace '{}': {}", shown, ec.message());
  }
  {
    errno = 0;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) {
      const int reason = errno;
      return with_reason(std::format("cannot open '{}' for writing", shown), reason);
    }
    errno = 0;
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    const int write_reason = f ? 0 : errno;
    errno = 0;
    f.close();
    if (!f) {
      const int reason = write_reason != 0 ? write_reason : errno;
      return with_reason(std::format("cannot write '{}'", shown), reason);
    }
  }
  if (executable && regular) {
    using enum std::filesystem::perms;
    std::filesystem::permissions(path, owner_exec | group_exec | others_exec, std::filesystem::perm_options::add, ec);
    if (ec) return std::format("cannot make '{}' executable: {}", shown, ec.message());
  }
  return std::nullopt;
}

namespace {

std::string diagnostic_link_symbol(std::string_view name, obj::target architecture) {
  const auto format = architecture == obj::target::aarch64_macos ? diagnostics::CxxSymbolFormat::macho
                                                                : diagnostics::CxxSymbolFormat::elf;
  return diagnostics::linker_symbol_text(name, format);
}

std::string diagnostic_link_object(std::string_view name) {
  if (name.empty()) return "an unnamed object";
  return std::format("'{}'", diagnostics::display_diagnostic_text(name));
}

Message describe_link_error(link::error error, std::string_view output) {
  if (const auto& symbol = error.competing_definitions) {
    const auto name = diagnostic_link_symbol(symbol->name, symbol->architecture);
    auto first = diagnostic_link_object(symbol->first.object);
    if (symbol->first.index == symbol->second.index) {
      return {.offset = std::nullopt,
              .text = std::format("duplicate symbol {}: one linked input defines this symbol twice", name),
              .where = {},
              .notes = {{std::format("both definitions are in {}", first)}},
              .code = "link.duplicate_symbol",
              .help = "Rebuild this object with exactly one definition of this symbol."};
    }
    auto second = diagnostic_link_object(symbol->second.object);
    if (first == second) {
      first += std::format(" (input #{})", symbol->first.index + 1);
      second += std::format(" (input #{})", symbol->second.index + 1);
    }
    return {.offset = std::nullopt,
            .text = std::format("duplicate symbol {}: two linked inputs define this symbol", name),
            .where = {},
            .notes = {{std::format("the first definition is in {}", first)},
                      {std::format("the second definition is in {}", second)}},
            .code = "link.duplicate_symbol",
            .help = "Link exactly one definition of this symbol. Remove a repeated input or, if both definitions are "
                    "needed, give them distinct names or internal linkage where appropriate."};
  }
  if (!error.missing_definition)
    return {.offset = std::nullopt, .text = std::move(error.message), .where = {}};
  const auto& symbol = *error.missing_definition;
  const auto output_name = diagnostics::display_diagnostic_text(output);
  const auto context = symbol.object.empty() && obj::is_wasm(symbol.architecture)
                           ? std::format("the symbol is required while linking '{}'", output_name)
                           : std::format("{} references this symbol while linking '{}'",
                                         diagnostic_link_object(symbol.object), output_name);
  return {.offset = std::nullopt,
          .text = std::format("undefined symbol {}: no linked input provides a matching definition",
                              diagnostic_link_symbol(symbol.name, symbol.architecture)),
          .where = {},
          .notes = {{context}},
          .code = "link.undefined_symbol",
          .help = "Add the source or object file that defines this symbol. If you already linked its definition, "
                  "check that its signature and language linkage match the declaration."};
}

}  // namespace

engine::query_task<Linked> Link::run(engine::Ctx& cx, ProgramId p) {
  const ProgramInputs& in = cx.fetch<ProgramIn>(p);
  Linked out;
  if (in.shared_soname && (in.dynamic || in.archive_link || !in.darwin_dylibs.empty())) {
    out.errors.push_back("shared ELF output requires source or ordinary object inputs");
    co_return out;
  }
  if (in.dylib_install_name && (in.dynamic || in.archive_link || in.shared_soname || !in.darwin_dylibs.empty())) {
    out.errors.push_back("Mach-O shared output requires source or ordinary object inputs");
    co_return out;
  }
  const auto effects = effect_link_verification(in);
  if (in.check_policies && effects == EffectVerification::unavailable) {
    out.diagnostics.push_back(unsupported_policy_link_diagnostic(in));
    co_return out;
  }
  const auto& units = co_await cx.fetch<ConfiguredModuleUnits>(module_inputs(in.tus, in.module_artifacts));
  const auto compile_keys = units | std::views::transform([&](TuId tu) {
    return Tu::Key{tu, in.check_policies, in.optimization, in.tuning};
  });
  const auto tus = co_await cx.par_map<Tu>(compile_keys);
  for (std::size_t i = 0; i < in.tus.size(); ++i) {
    if (!tus[i].get().object) out.errors.push_back(std::format("translation unit {} did not compile", in.tus[i].n));
  }
  if (!out.errors.empty()) co_return out;

  std::vector<std::optional<obj::object>> prepared_sources(tus.size());
  const auto source_object = [&](std::size_t i) -> const obj::object& {
    return prepared_sources[i] ? *prepared_sources[i] : *tus[i].get().object;
  };
  if (in.check_policies) {
    const auto ids = units | std::views::transform(&TuId::n) | std::ranges::to<std::vector>();
    const auto sources = universe().in->intern_seq<ast::u32>(ids);
    const auto keys = units | std::views::transform([sources, effects](TuId unit) {
      return PolicyCheckUnit{sources, unit, true, effects};
    });
    const auto policies = co_await cx.par_map<CheckPolicies>(keys);
    for (std::size_t i = 0; i < policies.size(); ++i) {
      const auto& policy = policies[i].get();
      if (!policy.messages.empty()) {
        out.diagnostics.append_range(policy.messages);
        continue;
      }
      // Tag each source object before the archive operands put it in command-line order.
      auto& object = prepared_sources[i].emplace(*tus[i].get().object);
      if (auto error = embed_policy_contracts(object, tus[i].get(), policy.contracts))
        out.diagnostics.push_back({.offset = std::nullopt, .text = std::format("{}: {}", object.name, *error),
                                   .where = "ycxx", .code = "policy.link.object_contract"});
    }
    if (!out.diagnostics.empty()) co_return out;
  }
  const auto declarations = co_await cx.par_map<ModuleObjectDeclarations>(units);
  for (std::size_t i = 0; i < declarations.size(); ++i) {
    const auto& entries = declarations[i].get();
    if (entries.empty() || obj::is_wasm(source_object(i).arch)) continue;
    if (!prepared_sources[i]) prepared_sources[i] = *tus[i].get().object;
    if (auto error = obj::stamp_module_declarations(*prepared_sources[i], entries))
      out.errors.push_back(std::format("{}: {}", prepared_sources[i]->name, *error));
  }
  if (!out.errors.empty()) co_return out;
  if (const auto& hosted = in.hosted_linux) {
    // ycxx's own objects enter the hosted linker as relocatable ELF, like every other operand.
    std::vector<link::elf::hosted::input> inputs;
    inputs.reserve(hosted->operands.size());
    for (const auto [source, index] : hosted->operands) {
      if (!source) {
        inputs.push_back(hosted->files[index]);
        continue;
      }
      const obj::object& object = source_object(index);
      auto file = obj::elf::write_object(object);
      if (!file) {
        out.errors.push_back(std::format("{}: {}", object.name, file.error()));
        co_return out;
      }
      inputs.push_back({link::elf::hosted::input_kind::object,
                        obj::archive::input(object.name, std::string(file->begin(), file->end()))});
    }
    auto image = link::elf::hosted::link(inputs, hosted->options);
    if (image) out.image = std::move(*image);
    else out.errors.push_back(std::move(image.error()));
    co_return out;
  }
  std::vector<obj::object> objects;
  if (const auto& archive_link = in.archive_link) {
    if (in.dynamic) {
      out.errors.push_back("archive inputs require a static x86-64 Linux executable link");
      co_return out;
    }
    std::vector<link::static_operand> operands;
    operands.reserve(archive_link->operands.size());
    for (const auto [kind, index] : archive_link->operands) {
      switch (kind) {
        case LinkOperand::Kind::source:
          operands.emplace_back(std::cref(source_object(index)));
          break;
        case LinkOperand::Kind::object: operands.emplace_back(std::cref(in.objects[index])); break;
        case LinkOperand::Kind::archive:
        case LinkOperand::Kind::darwin_runtime_archive:
        case LinkOperand::Kind::wasm_runtime_archive:
          operands.emplace_back(std::cref(archive_link->archives[index]));
          break;
      }
    }
    auto selected = obj::is_elf(archive_link->target)
                        ? link::elf::select_archive_members(operands)
                        : obj::is_wasm(archive_link->target)
                              ? link::wasm::select_archive_members(operands, archive_link->undefined)
                              : link::select_archive_members(operands, archive_link->undefined);
    if (!selected) {
      out.errors.push_back(std::move(selected.error()));
      co_return out;
    }
    objects = std::move(*selected);
    if (obj::is_wasm(archive_link->target) && !objects.empty() && objects.front().arch != archive_link->target) {
      out.errors.push_back(std::format("{}: archive object target '{}' does not match requested WebAssembly target",
                                       objects.front().name,
                                       objects.front().arch == obj::target::wasm64 ? "wasm64" : "wasm32"));
      co_return out;
    }
  } else {
    objects.reserve(in.tus.size() + in.objects.size());
    for (std::size_t i = 0; i < tus.size(); ++i) {
      if (prepared_sources[i]) objects.push_back(std::move(*prepared_sources[i]));
      else objects.push_back(*tus[i].get().object);
    }
    objects.append_range(in.objects);
  }
  if (auto error = obj::check_module_pairings(objects)) {
    out.errors.push_back(std::move(*error));
    co_return out;
  }
  if (in.check_policies) {
    // The Darwin selector retains the ordinary inputs as a prefix before runtime members.
    out.diagnostics = check_object_policies(objects, in.tus.size() + in.objects.size());
    if (!out.diagnostics.empty()) co_return out;
  }
  if (in.shared_soname) {
    auto image = link::elf::link_shared(objects, *in.shared_soname);
    if (image) out.image = std::move(*image);
    else out.errors.push_back(std::move(image.error()));
    co_return out;
  }
  if (in.dylib_install_name) {
    auto image = link::link(objects, {.identifier = in.identifier, .dylibs = {}, .install_name = in.dylib_install_name});
    if (image) out.image = std::move(*image);
    else for (link::error& error : image.error())
      out.diagnostics.push_back(describe_link_error(std::move(error), in.identifier));
    co_return out;
  }
  if (!objects.empty() && obj::is_elf(objects.front().arch)) {
    if (auto selection = link::elf::select_comdat_groups(objects, in.dynamic.has_value()); !selection) {
      out.errors.push_back(std::move(selection.error()));
      co_return out;
    }
  }
  std::optional<link::wasm::options> wasm_opts_with_direct;
  const link::wasm::options* wasm_opts_ptr = in.wasm_options ? &*in.wasm_options : nullptr;
  if (in.archive_link && obj::is_wasm(in.archive_link->target)) {
    wasm_opts_with_direct = in.wasm_options ? *in.wasm_options : link::wasm::options{};
    wasm_opts_with_direct->direct_object_count = in.tus.size() + in.objects.size();
    wasm_opts_ptr = &*wasm_opts_with_direct;
  }
  auto image = link_executable(objects, in.identifier, in.dynamic ? &*in.dynamic : nullptr, in.darwin_dylibs,
                               wasm_opts_ptr);
  if (!image) {
    for (link::error& error : image.error()) out.diagnostics.push_back(describe_link_error(std::move(error), in.identifier));
    co_return out;
  }
  if (!objects.empty() && obj::is_elf(objects.front().arch) &&
      !std::ranges::any_of(objects, [](const obj::object& o) { return defines_symbol(o, "_start"); })) {
    for (std::size_t i = 0; i < in.tus.size(); ++i) {
      if (!defines_symbol(*tus[i].get().object, "main")) continue;
      const auto& tu = co_await cx.fetch<TuUnit>(units[i]);
      if (!has_valid_linux_main(tu, *universe().in))
        out.errors.push_back(std::format("{}: Linux startup requires 'int main()' or 'int main(int, char**)'", tu.name));
    }
    if (!out.errors.empty()) co_return out;
  }
  out.image = std::move(*image);
  co_return out;
}

obj::object wasm_reactor_startup(bool is_wasm64) {
  namespace ow = obj::wasm;
  ow::module m;
  m.types.push_back(ow::func_type{{}, {}});

  ow::import_entry mem_imp;
  mem_imp.module_name = "env";
  mem_imp.field_name = "__linear_memory";
  mem_imp.kind = ow::external_kind::memory;
  mem_imp.memory = is_wasm64 ? ow::limits::make_64(0) : ow::limits::make_32(0);
  m.imports.push_back(std::move(mem_imp));

  ow::import_entry ctors_imp;
  ctors_imp.module_name = "env";
  ctors_imp.field_name = "__wasm_call_ctors";
  ctors_imp.kind = ow::external_kind::func;
  ctors_imp.type_index = 0;
  m.imports.push_back(std::move(ctors_imp));

  m.functions.push_back(0);  // func index 1 = _initialize
  m.globals.push_back(ow::global_entry{{ow::val_type::i32(), true}, {0x41, 0x00, 0x0B}});
  m.exports.push_back({"_initialize", ow::external_kind::func, 1});

  ow::code_body body;
  body.expr.push_back(0x23);  // global.get _initialize.initialized
  const std::uint32_t g1_off = static_cast<std::uint32_t>(body.expr.size());
  ow::append_uleb32_padded5(body.expr, 0);
  body.expr.push_back(0x04);  // if (void)
  body.expr.push_back(0x40);
  body.expr.push_back(0x00);  //   unreachable (trap on double _initialize)
  body.expr.push_back(0x0B);  // end
  body.expr.push_back(0x41);  // i32.const 1
  body.expr.push_back(0x01);
  body.expr.push_back(0x24);  // global.set _initialize.initialized
  const std::uint32_t g2_off = static_cast<std::uint32_t>(body.expr.size());
  ow::append_uleb32_padded5(body.expr, 0);
  body.expr.push_back(0x10);  // call __wasm_call_ctors
  const std::uint32_t call_off = static_cast<std::uint32_t>(body.expr.size());
  ow::append_uleb32_padded5(body.expr, 0);
  body.expr.push_back(0x0B);  // end
  m.code.push_back(std::move(body));

  ow::linking_info linking;
  linking.version = ow::linking_version;
  linking.target_arch = is_wasm64 ? "wasm64" : "wasm32";
  linking.symbols.push_back(ow::symbol_info{
      .kind = ow::symbol_kind::function,
      .flags = ow::symbol_flags::binding_global | ow::symbol_flags::exported | ow::symbol_flags::no_strip,
      .name = "_initialize",
      .index = 1,
  });
  linking.symbols.push_back(ow::symbol_info{
      .kind = ow::symbol_kind::function,
      .flags = ow::symbol_flags::binding_global | ow::symbol_flags::undefined,
      .name = "__wasm_call_ctors",
      .index = 0,
  });
  linking.symbols.push_back(ow::symbol_info{
      .kind = ow::symbol_kind::global,
      .flags = ow::symbol_flags::binding_local,
      .name = "_initialize.initialized",
      .index = 0,
  });
  m.linking = std::move(linking);

  std::vector<ow::target_feature> features;
  if (is_wasm64) features.push_back({ow::feature_prefix::used, "memory64"});
  features.push_back({ow::feature_prefix::used, "mutable-globals"});
  m.target_features = std::move(features);

  const ow::section_layout sl = ow::compute_section_layout(m);
  const auto cl = ow::compute_code_layout(m);
  const std::uint32_t expr_base = cl[0].expr_offset;
  ow::reloc_section rc;
  rc.name = "CODE";
  rc.target_section_index = *sl.code;
  rc.entries = {
      {ow::reloc_type::global_index_leb, expr_base + g1_off, 2, 0},
      {ow::reloc_type::global_index_leb, expr_base + g2_off, 2, 0},
      {ow::reloc_type::function_index_leb, expr_base + call_off, 1, 0},
  };
  m.relocs.push_back(std::move(rc));

  obj::object o;
  o.name = "<ycxx WASI reactor startup>";
  o.arch = is_wasm64 ? obj::target::wasm64 : obj::target::wasm32;
  o.wasm = std::move(m);
  return o;
}

obj::object wasm64_reactor_startup() { return wasm_reactor_startup(true); }

std::string linux_glibc_startup_elf(bool is_aarch64) {
  obj::object startup;
  startup.name = "<ycxx glibc startup>";
  startup.arch = is_aarch64 ? obj::target::aarch64_linux : obj::target::x86_64_linux;
  const auto text = startup.add_section(obj::standard_section::text);
  startup.define("_start", obj::binding::global, text);
  const auto data = startup.add_section(obj::standard_section::data);
  startup.sections[data].align(3);
  startup.define("__dso_handle", obj::binding::global, data);
  startup.sections[data].emit(std::array<std::uint8_t, 8>{});
  auto& code = startup.sections[text];
  const auto sym_main = startup.reference("main");
  const auto sym_start_main = startup.reference("__libc_start_main");
  if (!is_aarch64) {
    // AMD64 System V ABI: __libc_start_main(main, argc, argv, init, fini, rtld_fini, stack_end).
    code.emit(std::array<std::uint8_t, 18>{
        0x31, 0xed,                    // xor ebp, ebp
        0x49, 0x89, 0xd1,              // mov r9, rdx       (rtld_fini)
        0x5e,                          // pop rsi           (argc)
        0x48, 0x89, 0xe2,              // mov rdx, rsp      (argv)
        0x48, 0x83, 0xe4, 0xf0,        // and rsp, -16
        0x50,                          // push rax          (align stack)
        0x54,                          // push rsp          (stack_end)
        0x45, 0x31, 0xc0,              // xor r8d, r8d      (fini = nullptr)
    });
    code.emit(std::array<std::uint8_t, 9>{
        0x31, 0xc9,                    // xor ecx, ecx      (init = nullptr)
        0x48, 0x8d, 0x3d, 0, 0, 0, 0,  // lea rdi, [rip + main]
    });
    code.relocate(obj::reloc_kind::x86_64_pc32, sym_main, -4);
    code.emit(std::array<std::uint8_t, 5>{0xe8, 0, 0, 0, 0});  // call __libc_start_main
    code.relocate(obj::reloc_kind::x86_64_plt32, sym_start_main, -4);
    code.emit(std::array<std::uint8_t, 1>{0xf4});  // hlt
  } else {
    // AAPCS64 Linux ABI: __libc_start_main(main, argc, argv, init, fini, rtld_fini, stack_end).
    code.emit(std::array<std::uint8_t, 32>{
        0x1d, 0x00, 0x80, 0xd2,  // mov x29, #0
        0x1e, 0x00, 0x80, 0xd2,  // mov x30, #0
        0xe5, 0x03, 0x00, 0xaa,  // mov x5, x0        (rtld_fini)
        0xe1, 0x03, 0x40, 0xf9,  // ldr x1, [sp]      (argc)
        0xe2, 0x23, 0x00, 0x91,  // add x2, sp, #8    (argv)
        0xe6, 0x03, 0x00, 0x91,  // mov x6, sp        (stack_end)
        0x03, 0x00, 0x80, 0xd2,  // mov x3, #0        (init = nullptr)
        0x04, 0x00, 0x80, 0xd2,  // mov x4, #0        (fini = nullptr)
    });
    code.emit(std::array<std::uint8_t, 4>{0x00, 0x00, 0x00, 0x90});  // adrp x0, main
    code.relocate(obj::reloc_kind::page21, sym_main);
    code.emit(std::array<std::uint8_t, 4>{0x00, 0x00, 0x00, 0x91});  // add x0, x0, :lo12:main
    code.relocate(obj::reloc_kind::pageoff12, sym_main);
    code.emit(std::array<std::uint8_t, 4>{0x00, 0x00, 0x00, 0x94});  // bl __libc_start_main
    code.relocate(obj::reloc_kind::branch26, sym_start_main);
    code.emit(std::array<std::uint8_t, 4>{0x00, 0x00, 0x20, 0xd4});  // brk #0
  }
  const auto bytes = obj::elf::write_object(startup);
  if (!bytes) return {};
  return std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size());
}

}  // namespace ycxx::pipeline
