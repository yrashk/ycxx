// Linker-native in-memory target ABI manifests for zero-sysroot dynamic linking (#3679).
//
// Instead of synthesizing stub `.so` / `.dylib` files on disk, ycxx's ELF and Mach-O linkers
// consume compact in-memory tables of ABI facts (SONAME/install_name, exported symbol name,
// ELF symbol version, symbol kind/size, and minimum OS/libc version) directly during resolution.
// All entries are clean-room ABI facts from published psABI / POSIX / ISO C / Apple arm64 specs.
export module ycxx.link.abi_manifest;

import std;

export namespace ycxx::link {

struct abi_version {
  std::uint16_t major = 0;
  std::uint16_t minor = 0;
  std::uint16_t patch = 0;

  constexpr bool empty() const noexcept { return major == 0 && minor == 0 && patch == 0; }
  constexpr auto operator<=>(const abi_version&) const = default;

  std::string format() const {
    if (empty()) return {};
    if (patch != 0) return std::format("{}.{}.{}", major, minor, patch);
    return std::format("{}.{}", major, minor);
  }
};

enum class abi_symbol_kind : std::uint8_t { function, object };

struct abi_symbol {
  std::string_view name;
  std::string_view soname;        // e.g. "libc.so.6", "libm.so.6", "/usr/lib/libSystem.B.dylib"
  std::string_view version_name;  // e.g. "GLIBC_2.2.5", "GLIBC_2.17", "GLIBC_2.25" (empty on Darwin)
  abi_symbol_kind kind = abi_symbol_kind::function;
  std::uint32_t size = 0;         // object size for R_*_COPY relocations (e.g. 8 for environ/stdio)
  abi_version introduced{};       // minimum OS/libc version introducing this symbol
  abi_version removed{};          // optional removal version (empty = still present)

  constexpr bool available_in(abi_version target) const noexcept {
    if (target.empty()) return removed.empty();
    if (!introduced.empty() && target < introduced) return false;
    if (!removed.empty() && target >= removed) return false;
    return true;
  }
};

enum class abi_lookup_status : std::uint8_t { not_found, requires_newer_version, removed_in_version };

struct abi_lookup_error {
  abi_lookup_status status = abi_lookup_status::not_found;
  const abi_symbol* symbol = nullptr;
};

struct abi_manifest {
  std::string_view target_name;
  std::string_view platform_label;  // e.g. "glibc", "macOS"
  std::string_view interpreter;     // PT_INTERP for ELF; empty for Mach-O
  std::uint16_t elf_machine = 0;    // EM_X86_64 (62), EM_AARCH64 (183), or 0 for Mach-O
  std::span<const abi_symbol> symbols;

  std::expected<const abi_symbol*, abi_lookup_error> lookup(std::string_view name,
                                                            abi_version target_ver = {}) const noexcept {
    const abi_symbol* newer = nullptr;
    const abi_symbol* removed = nullptr;
    for (const abi_symbol& s : symbols) {
      if (s.name != name) continue;
      if (s.available_in(target_ver)) return &s;
      if (!target_ver.empty() && !s.introduced.empty() && target_ver < s.introduced) {
        if (!newer || s.introduced < newer->introduced) newer = &s;
      } else if (!target_ver.empty() && !s.removed.empty() && target_ver >= s.removed) {
        removed = &s;
      }
    }
    if (newer) return std::unexpected(abi_lookup_error{abi_lookup_status::requires_newer_version, newer});
    if (removed) return std::unexpected(abi_lookup_error{abi_lookup_status::removed_in_version, removed});
    return std::unexpected(abi_lookup_error{abi_lookup_status::not_found, nullptr});
  }
};

namespace detail {

inline constexpr std::array<abi_symbol, 200> glibc_x86_64_symbols = {{
    // Process startup & termination (GLIBC_2.2.5 baseline on x86_64)
    {"__libc_start_main", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"exit", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"_exit", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"_Exit", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"abort", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"__cxa_atexit", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"__cxa_finalize", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    // Memory allocation
    {"malloc", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"calloc", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"realloc", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"free", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"posix_memalign", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"aligned_alloc", "libc.so.6", "GLIBC_2.16", abi_symbol_kind::function, 0, {2, 16, 0}, {}},
    // Memory & string routines
    {"memcpy", "libc.so.6", "GLIBC_2.14", abi_symbol_kind::function, 0, {2, 14, 0}, {}},
    {"memmove", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"memset", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"memcmp", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"memchr", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"strlen", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"strcmp", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"strncmp", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"strcpy", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"strncpy", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"strchr", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"strstr", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    // Standard I/O
    {"stdin", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::object, 8, {2, 2, 5}, {}},
    {"stdout", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::object, 8, {2, 2, 5}, {}},
    {"stderr", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::object, 8, {2, 2, 5}, {}},
    {"environ", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::object, 8, {2, 2, 5}, {}},
    {"puts", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"putchar", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fputs", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fputc", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fwrite", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fread", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fopen", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fclose", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fflush", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"printf", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fprintf", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"snprintf", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"vsnprintf", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"sprintf", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    // POSIX / OS primitives & versioned glibc additions
    {"read", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"write", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"open", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"openat", "libc.so.6", "GLIBC_2.4", abi_symbol_kind::function, 0, {2, 4, 0}, {}},
    {"close", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"lseek", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fsync", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"mmap", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"munmap", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"ioctl", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"getenv", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"__errno_location", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"strerror_r", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"clock_gettime", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"nanosleep", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"sched_yield", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"sysconf", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"getpid", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"dl_iterate_phdr", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"getrandom", "libc.so.6", "GLIBC_2.25", abi_symbol_kind::function, 0, {2, 25, 0}, {}},
    {"gettid", "libc.so.6", "GLIBC_2.30", abi_symbol_kind::function, 0, {2, 30, 0}, {}},
    {"pthread_create", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_join", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_detach", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"arc4random", "libc.so.6", "GLIBC_2.36", abi_symbol_kind::function, 0, {2, 36, 0}, {}},
    // libm.so.6 math functions (as_needed: emitted only when referenced)
    {"sin", "libm.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"cos", "libm.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"tan", "libm.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"sqrt", "libm.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"pow", "libm.so.6", "GLIBC_2.29", abi_symbol_kind::function, 0, {2, 29, 0}, {}},
    {"exp", "libm.so.6", "GLIBC_2.29", abi_symbol_kind::function, 0, {2, 29, 0}, {}},
    {"log", "libm.so.6", "GLIBC_2.29", abi_symbol_kind::function, 0, {2, 29, 0}, {}},
    {"fabs", "libm.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    // Additional glibc / libm / dynamic loader symbols referenced by libycxx & libgcc_eh
    {"__ctype_get_mb_cur_max", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"__cxa_thread_atexit_impl", "libc.so.6", "GLIBC_2.18", abi_symbol_kind::function, 0, {2, 18, 0}, {}},
    {"__isoc23_strtol", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__isoc23_strtoll", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__isoc23_strtoul", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__isoc23_strtoull", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__isoc23_wcstol", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__isoc23_wcstoll", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__isoc23_wcstoul", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__isoc23_wcstoull", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__libc_single_threaded", "libc.so.6", "GLIBC_2.32", abi_symbol_kind::object, 1, {2, 32, 0}, {}},
    {"__sched_cpucount", "libc.so.6", "GLIBC_2.6", abi_symbol_kind::function, 0, {2, 6, 0}, {}},
    {"__tls_get_addr", "ld-linux-x86-64.so.2", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"_dl_find_object", "libc.so.6", "GLIBC_2.35", abi_symbol_kind::function, 0, {2, 35, 0}, {}},
    {"btowc", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"catclose", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"catgets", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"catopen", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"chdir", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"clock_getres", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"clock_nanosleep", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"closedir", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"dirfd", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"dladdr", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"fchmod", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fchmodat", "libc.so.6", "GLIBC_2.4", abi_symbol_kind::function, 0, {2, 4, 0}, {}},
    {"fdopendir", "libc.so.6", "GLIBC_2.4", abi_symbol_kind::function, 0, {2, 4, 0}, {}},
    {"fegetenv", "libm.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fegetround", "libm.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"ferror", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fesetenv", "libm.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fgets", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fgetwc", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fileno", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fputwc", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fputws", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"freelocale", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"fseek", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"fstat", "libc.so.6", "GLIBC_2.33", abi_symbol_kind::function, 0, {2, 33, 0}, {}},
    {"fstatat", "libc.so.6", "GLIBC_2.33", abi_symbol_kind::function, 0, {2, 33, 0}, {}},
    {"getc", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"getcwd", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"getentropy", "libc.so.6", "GLIBC_2.25", abi_symbol_kind::function, 0, {2, 25, 0}, {}},
    {"getpagesize", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"isatty", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"iswalpha_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"iswblank_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"iswcntrl_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"iswdigit_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"iswlower_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"iswprint_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"iswpunct_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"iswspace_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"iswupper_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"iswxdigit_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"link", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"localeconv", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"lstat", "libc.so.6", "GLIBC_2.33", abi_symbol_kind::function, 0, {2, 33, 0}, {}},
    {"mbrtowc", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"mkdir", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"mprotect", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"newlocale", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"nl_langinfo_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"opendir", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"pthread_attr_destroy", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"pthread_attr_init", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"pthread_attr_setstacksize", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_cond_broadcast", "libc.so.6", "GLIBC_2.3.2", abi_symbol_kind::function, 0, {2, 3, 2}, {}},
    {"pthread_cond_wait", "libc.so.6", "GLIBC_2.3.2", abi_symbol_kind::function, 0, {2, 3, 2}, {}},
    {"pthread_getspecific", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_key_create", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_mutex_lock", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"pthread_mutex_unlock", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"pthread_once", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_self", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"pthread_setname_np", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_setspecific", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_sigmask", "libc.so.6", "GLIBC_2.32", abi_symbol_kind::function, 0, {2, 32, 0}, {}},
    {"putc", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"readdir", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"readlink", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"realpath", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"regcomp", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"regfree", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"remove", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"rename", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"rewinddir", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"sched_getaffinity", "libc.so.6", "GLIBC_2.3.4", abi_symbol_kind::function, 0, {2, 3, 4}, {}},
    {"setlocale", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"setvbuf", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"sigdelset", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"sigemptyset", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"sigfillset", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"sigprocmask", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"stat", "libc.so.6", "GLIBC_2.33", abi_symbol_kind::function, 0, {2, 33, 0}, {}},
    {"statvfs", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"strcoll_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"strftime", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"strftime_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"strnlen", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"strtod", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"strtof", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"strtold", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"strxfrm_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"symlink", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"syscall", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"tolower_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"toupper_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"towlower_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"towupper_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"truncate", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"ungetc", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"ungetwc", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"unlinkat", "libc.so.6", "GLIBC_2.4", abi_symbol_kind::function, 0, {2, 4, 0}, {}},
    {"uselocale", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"utimensat", "libc.so.6", "GLIBC_2.6", abi_symbol_kind::function, 0, {2, 6, 0}, {}},
    {"wcrtomb", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"wcscoll_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"wcsftime_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"wcstod", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"wcstof", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"wcstold", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
    {"wcsxfrm_l", "libc.so.6", "GLIBC_2.3", abi_symbol_kind::function, 0, {2, 3, 0}, {}},
    {"writev", "libc.so.6", "GLIBC_2.2.5", abi_symbol_kind::function, 0, {2, 2, 5}, {}},
}};

inline constexpr std::array<abi_symbol, 200> glibc_aarch64_symbols = {{
    // Process startup & termination (GLIBC_2.17 baseline on aarch64)
    {"__libc_start_main", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"exit", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"_exit", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"_Exit", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"abort", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"__cxa_atexit", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"__cxa_finalize", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    // Memory allocation
    {"malloc", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"calloc", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"realloc", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"free", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"posix_memalign", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"aligned_alloc", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    // Memory & string routines
    {"memcpy", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"memmove", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"memset", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"memcmp", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"memchr", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strlen", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strcmp", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strncmp", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strcpy", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strncpy", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strchr", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strstr", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    // Standard I/O
    {"stdin", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::object, 8, {2, 17, 0}, {}},
    {"stdout", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::object, 8, {2, 17, 0}, {}},
    {"stderr", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::object, 8, {2, 17, 0}, {}},
    {"environ", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::object, 8, {2, 17, 0}, {}},
    {"puts", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"putchar", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fputs", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fputc", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fwrite", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fread", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fopen", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fclose", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fflush", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"printf", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fprintf", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"snprintf", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"vsnprintf", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"sprintf", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    // POSIX / OS primitives & versioned glibc additions
    {"read", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"write", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"open", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"openat", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"close", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"lseek", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fsync", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"mmap", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"munmap", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"ioctl", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"getenv", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"__errno_location", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strerror_r", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"clock_gettime", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"nanosleep", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"sched_yield", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"sysconf", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"getpid", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"dl_iterate_phdr", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"getrandom", "libc.so.6", "GLIBC_2.25", abi_symbol_kind::function, 0, {2, 25, 0}, {}},
    {"gettid", "libc.so.6", "GLIBC_2.30", abi_symbol_kind::function, 0, {2, 30, 0}, {}},
    {"pthread_create", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_join", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_detach", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"arc4random", "libc.so.6", "GLIBC_2.36", abi_symbol_kind::function, 0, {2, 36, 0}, {}},
    // libm.so.6 math functions
    {"sin", "libm.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"cos", "libm.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"tan", "libm.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"sqrt", "libm.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"pow", "libm.so.6", "GLIBC_2.29", abi_symbol_kind::function, 0, {2, 29, 0}, {}},
    {"exp", "libm.so.6", "GLIBC_2.29", abi_symbol_kind::function, 0, {2, 29, 0}, {}},
    {"log", "libm.so.6", "GLIBC_2.29", abi_symbol_kind::function, 0, {2, 29, 0}, {}},
    {"fabs", "libm.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    // Additional glibc / libm / dynamic loader symbols referenced by libycxx & libgcc_eh
    {"__ctype_get_mb_cur_max", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"__cxa_thread_atexit_impl", "libc.so.6", "GLIBC_2.18", abi_symbol_kind::function, 0, {2, 18, 0}, {}},
    {"__isoc23_strtol", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__isoc23_strtoll", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__isoc23_strtoul", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__isoc23_strtoull", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__isoc23_wcstol", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__isoc23_wcstoll", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__isoc23_wcstoul", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__isoc23_wcstoull", "libc.so.6", "GLIBC_2.38", abi_symbol_kind::function, 0, {2, 38, 0}, {}},
    {"__libc_single_threaded", "libc.so.6", "GLIBC_2.32", abi_symbol_kind::object, 1, {2, 32, 0}, {}},
    {"__sched_cpucount", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"__tls_get_addr", "ld-linux-aarch64.so.1", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"_dl_find_object", "libc.so.6", "GLIBC_2.35", abi_symbol_kind::function, 0, {2, 35, 0}, {}},
    {"btowc", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"catclose", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"catgets", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"catopen", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"chdir", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"clock_getres", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"clock_nanosleep", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"closedir", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"dirfd", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"dladdr", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"fchmod", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fchmodat", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fdopendir", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fegetenv", "libm.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fegetround", "libm.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"ferror", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fesetenv", "libm.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fgets", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fgetwc", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fileno", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fputwc", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fputws", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"freelocale", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fseek", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"fstat", "libc.so.6", "GLIBC_2.33", abi_symbol_kind::function, 0, {2, 33, 0}, {}},
    {"fstatat", "libc.so.6", "GLIBC_2.33", abi_symbol_kind::function, 0, {2, 33, 0}, {}},
    {"getc", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"getcwd", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"getentropy", "libc.so.6", "GLIBC_2.25", abi_symbol_kind::function, 0, {2, 25, 0}, {}},
    {"getpagesize", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"isatty", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"iswalpha_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"iswblank_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"iswcntrl_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"iswdigit_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"iswlower_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"iswprint_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"iswpunct_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"iswspace_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"iswupper_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"iswxdigit_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"link", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"localeconv", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"lstat", "libc.so.6", "GLIBC_2.33", abi_symbol_kind::function, 0, {2, 33, 0}, {}},
    {"mbrtowc", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"mkdir", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"mprotect", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"newlocale", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"nl_langinfo_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"opendir", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"pthread_attr_destroy", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"pthread_attr_init", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"pthread_attr_setstacksize", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_cond_broadcast", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"pthread_cond_wait", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"pthread_getspecific", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_key_create", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_mutex_lock", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"pthread_mutex_unlock", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"pthread_once", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_self", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"pthread_setname_np", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_setspecific", "libc.so.6", "GLIBC_2.34", abi_symbol_kind::function, 0, {2, 34, 0}, {}},
    {"pthread_sigmask", "libc.so.6", "GLIBC_2.32", abi_symbol_kind::function, 0, {2, 32, 0}, {}},
    {"putc", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"readdir", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"readlink", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"realpath", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"regcomp", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"regfree", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"remove", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"rename", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"rewinddir", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"sched_getaffinity", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"setlocale", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"setvbuf", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"sigdelset", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"sigemptyset", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"sigfillset", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"sigprocmask", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"stat", "libc.so.6", "GLIBC_2.33", abi_symbol_kind::function, 0, {2, 33, 0}, {}},
    {"statvfs", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strcoll_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strftime", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strftime_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strnlen", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strtod", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strtof", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strtold", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"strxfrm_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"symlink", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"syscall", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"tolower_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"toupper_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"towlower_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"towupper_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"truncate", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"ungetc", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"ungetwc", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"unlinkat", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"uselocale", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"utimensat", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"wcrtomb", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"wcscoll_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"wcsftime_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"wcstod", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"wcstof", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"wcstold", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"wcsxfrm_l", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
    {"writev", "libc.so.6", "GLIBC_2.17", abi_symbol_kind::function, 0, {2, 17, 0}, {}},
}};

inline constexpr std::array<abi_symbol, 32> darwin_arm64_symbols = {{
    {"_abs", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_exit", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"__exit", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_abort", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_malloc", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_calloc", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_realloc", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_free", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_posix_memalign", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_memcpy", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_memmove", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_memset", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_memcmp", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_strlen", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_puts", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_printf", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_fprintf", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_snprintf", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_fflush", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_read", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_write", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_open", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_close", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_mmap", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_munmap", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_getenv", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"___error", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_clock_gettime", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_getentropy", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_arc4random_buf", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_pthread_create", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
    {"_pthread_join", "/usr/lib/libSystem.B.dylib", {}, abi_symbol_kind::function, 0, {11, 0, 0}, {}},
}};

}  // namespace detail

inline constexpr abi_manifest glibc_x86_64_manifest{
    .target_name = "x86_64-pc-linux-gnu",
    .platform_label = "glibc",
    .interpreter = "/lib64/ld-linux-x86-64.so.2",
    .elf_machine = 62,
    .symbols = detail::glibc_x86_64_symbols,
};

inline constexpr abi_manifest glibc_aarch64_manifest{
    .target_name = "aarch64-unknown-linux-gnu",
    .platform_label = "glibc",
    .interpreter = "/lib/ld-linux-aarch64.so.1",
    .elf_machine = 183,
    .symbols = detail::glibc_aarch64_symbols,
};

inline constexpr abi_manifest darwin_arm64_manifest{
    .target_name = "arm64-apple-darwin",
    .platform_label = "macOS",
    .interpreter = {},
    .elf_machine = 0,
    .symbols = detail::darwin_arm64_symbols,
};

enum class abi_manifest_kind : std::uint8_t { none, glibc_x86_64, glibc_aarch64, darwin_arm64 };

constexpr const abi_manifest* abi_manifest_for(abi_manifest_kind kind) noexcept {
  switch (kind) {
    case abi_manifest_kind::none: return nullptr;
    case abi_manifest_kind::glibc_x86_64: return &glibc_x86_64_manifest;
    case abi_manifest_kind::glibc_aarch64: return &glibc_aarch64_manifest;
    case abi_manifest_kind::darwin_arm64: return &darwin_arm64_manifest;
  }
  return nullptr;
}

}  // namespace ycxx::link
