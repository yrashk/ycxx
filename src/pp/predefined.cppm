// The predefined macros (C++ [cpp.predefined], C23 N3220 §6.10.10), as the text of `<built-in>`.
// What ycxx defines beyond the draft is decided on #112 and recorded in DECISIONS §1.5:
// - its identity, `__ycxx__` and its version, and `__GNUC__` 4.2.1 as Clang has it (#229, which
//   revised #112), not `__clang__`;
// - the target's macros, generated from `ast::Target` (the source of layout), and checked against
//   Clang's for the same target by tests/own/pp/predefined-target.pp.cpp;
// - a feature-test macro only for a feature ycxx implements (`feature_macros`, which a slice that
//   completes a feature updates, as it updates the README's Status);
// - `__cpp_exceptions`, which the draft's table does not list, where the flip rule of #2050 holds
//   (`exceptions_macro`);
// - `__cpp_rtti` and `__GXX_RTTI`, which it does not list either, in a unit with RTTI, under the
//   same rule (`rtti_macros`, #3748).
// `__LINE__`, `__FILE__`, `__DATE__`, `__TIME__` and `__COUNTER__` are dynamic (:unit).
export module ycxx.pp:predefined;

import std;
import ycxx.ast.target;
import ycxx.ast.types;
import :spell;
import :system;

export namespace ycxx::pp {

struct FeatureMacro {
  std::string_view name;
  std::string_view value;
};

// [cpp.predefined], table "Feature-test macros": the features ycxx implements, with the values of
// the pinned draft.
inline constexpr std::array feature_macros{
    FeatureMacro{"__cpp_binary_literals", "201304L"},           // ycxx.lex
    FeatureMacro{"__cpp_char8_t", "202207L"},                   // [dcl.init.string]
    FeatureMacro{"__cpp_decltype_auto", "201304L"},             // θ step 1 (#279)
    FeatureMacro{"__cpp_generic_lambdas", "201304L"},           // θ step 3 (#281): not yet requires-clauses (#350)
    FeatureMacro{"__cpp_hex_float", "201603L"},                 // ycxx.lex
    FeatureMacro{"__cpp_init_captures", "201304L"},             // θ step 2 (#280): not yet packs (#281)
    FeatureMacro{"__cpp_multidimensional_subscript", "202211L"},  // #296
    FeatureMacro{"__cpp_named_character_escapes", "202606L"},   // ycxx.lex
    FeatureMacro{"__cpp_pp_embed", "202606L"},                  // ycxx.pp (#125)
    FeatureMacro{"__cpp_raw_strings", "200710L"},               // ycxx.lex
    FeatureMacro{"__cpp_return_type_deduction", "201304L"},     // θ step 1 (#279)
    FeatureMacro{"__cpp_unicode_literals", "200710L"},          // ycxx.lex
};

}  // namespace ycxx::pp

namespace ycxx::pp {

using ast::Builtin;
using ast::FloatFormat;

// A type as Clang's `__*_TYPE__` macros spell it.
constexpr std::string_view type_name(Builtin b) {
  switch (b) {
  case Builtin::signed_char: return "signed char";
  case Builtin::unsigned_char: return "unsigned char";
  case Builtin::short_: return "short";
  case Builtin::unsigned_short: return "unsigned short";
  case Builtin::int_: return "int";
  case Builtin::unsigned_int: return "unsigned int";
  case Builtin::long_: return "long int";
  case Builtin::unsigned_long: return "long unsigned int";
  case Builtin::long_long: return "long long int";
  case Builtin::unsigned_long_long: return "long long unsigned int";
  default: return "";
  }
}
// The integer-suffix of a constant of that type, and the length modifier of its printf format.
constexpr std::string_view suffix(Builtin b) {
  switch (b) {
  case Builtin::unsigned_int: return "U";
  case Builtin::long_: return "L";
  case Builtin::unsigned_long: return "UL";
  case Builtin::long_long: return "LL";
  case Builtin::unsigned_long_long: return "ULL";
  default: return "";
  }
}
constexpr std::string_view length_modifier(Builtin b) {
  switch (b) {
  case Builtin::signed_char:
  case Builtin::unsigned_char: return "hh";
  case Builtin::short_:
  case Builtin::unsigned_short: return "h";
  case Builtin::long_:
  case Builtin::unsigned_long: return "l";
  case Builtin::long_long:
  case Builtin::unsigned_long_long: return "ll";
  default: return "";
  }
}
constexpr Builtin unsigned_of(Builtin b) {
  switch (b) {
  case Builtin::signed_char: return Builtin::unsigned_char;
  case Builtin::short_: return Builtin::unsigned_short;
  case Builtin::int_: return Builtin::unsigned_int;
  case Builtin::long_: return Builtin::unsigned_long;
  case Builtin::long_long: return Builtin::unsigned_long_long;
  default: return b;
  }
}

// A floating constant with `digits` significant digits (0: its exact decimal value), as Clang
// prints `__FLT_MAX__`: no leading zeros in the exponent.
std::string floating(double v, int digits, std::string_view suffix) {
  std::string s = std::format("{:.{}e}", v, digits == 0 ? 40 : digits - 1);
  // BOOTSTRAP: -Wstringop-overread: the position of 'e' is kept across the erase, not found
  // again. At -O3 GCC 16.2 reports the second `s.find('e')` as reading SIZE_MAX bytes (#748).
  // Without the bug: the `digits == 0` block finds its own `e`, and `auto e = s.find('e');`
  // follows it.
  auto e = s.find('e');
  if (digits == 0) {  // the exact value: trailing zeros of the mantissa dropped
    auto last = s.find_last_not_of('0', e - 1);
    auto end = s[last] == '.' ? last : last + 1;
    s.erase(end, e - end);
    e = end;
  }
  std::string mantissa = s.substr(0, e);
  char sign = s[e + 1];
  std::string exponent = s.substr(e + 2);
  exponent.erase(0, std::min(exponent.find_first_not_of('0'), exponent.size() - 1));
  return std::format("{}e{}{}{}", mantissa, sign == '-' ? "-" : "+", exponent, suffix);
}

// `exact`: the limits printed exactly (Clang does so for _Float16's).
void float_family(std::string& out, std::string_view prefix, FloatFormat f, std::string_view suf, bool exact = false) {
  auto shape = ast::shape_of(f);
  const int p = shape.precision;
  const int max_exp = 1 << (shape.exponent - 1);
  const int min_exp = 3 - max_exp;
  const double log2 = std::log10(2.0);
  const int dig = static_cast<int>(std::floor((p - 1) * log2));
  const int decimal_dig = static_cast<int>(std::ceil(1 + p * log2));
  const double max_significand = 2.0 - std::ldexp(1.0, 1 - p);
  const int digits = exact ? 0 : decimal_dig;
  // The limits beyond binary64's range, as GCC spells them: rounded to `decimal_dig` significant
  // digits, x87's to 21 and binary128's to 36. Host long double can be binary64, so they are not
  // computed with host floating-point conversion.
  struct Spellings {
    std::string_view max, min, epsilon, denorm_min;
  };
  constexpr Spellings x87{"1.18973149535723176502e+4932", "3.36210314311209350626e-4932", "1.08420217248550443401e-19",
                          "3.64519953188247460253e-4951"};
  constexpr Spellings binary128{"1.18973149535723176508575932662800702e+4932", "3.36210314311209350626267781732175260e-4932",
                                "1.92592994438723585305597794258492732e-34", "6.47517511943802511092443895822764655e-4966"};
  const Spellings* spelled = f == FloatFormat::x87_extended ? &x87 : f == FloatFormat::binary128 ? &binary128 : nullptr;
  auto limit = [&](double significand, int exponent, std::string_view Spellings::* name) {
    if (spelled) return std::format("{}{}", spelled->*name, suf);
    return floating(std::ldexp(significand, exponent), digits, suf);
  };
  auto max = limit(max_significand, max_exp - 1, &Spellings::max);
  auto def = [&](std::string_view name, std::string value) { out += std::format("#define __{}_{}__ {}\n", prefix, name, value); };
  def("DECIMAL_DIG", std::to_string(decimal_dig));
  def("DENORM_MIN", limit(1.0, min_exp - p, &Spellings::denorm_min));
  def("DIG", std::to_string(dig));
  def("EPSILON", limit(1.0, 1 - p, &Spellings::epsilon));
  def("HAS_DENORM", "1");
  def("HAS_INFINITY", "1");
  def("HAS_QUIET_NAN", "1");
  def("MANT_DIG", std::to_string(p));
  def("MAX_10_EXP", std::to_string(static_cast<int>(std::floor((max_exp - 1) * log2 + std::log10(max_significand)))));
  def("MAX_EXP", std::to_string(max_exp));
  def("MAX", max);
  def("MIN_10_EXP", std::format("({})", static_cast<int>(std::ceil((min_exp - 1) * log2))));
  def("MIN_EXP", std::format("({})", min_exp));
  def("MIN", limit(1.0, min_exp - 1, &Spellings::min));
  def("NORM_MAX", max);
}

std::string target_macros_for(const ast::Target& t, ast::Compatibility compatibility,
                              ast::TargetEnvironment env, ast::TargetVersion version, bool c23) {
  std::string out;
  auto def = [&](std::string_view name, auto value) { out += std::format("#define {} {}\n", name, value); };
  auto bits = [&](Builtin b) { return 8u * t[b].size; };
  auto max_of = [&](Builtin b) -> std::string {
    unsigned n = bits(b);
    bool uns = ast::is_standard_unsigned(b);
    std::uint64_t m = n == 64 ? (uns ? ~0ull : ~0ull >> 1) : (uns ? (1ull << n) - 1 : (1ull << (n - 1)) - 1);
    return std::format("{}{}", m, suffix(b));
  };
  const bool darwin = t.operating_system == ast::OperatingSystem::darwin;
  if (darwin) {
    def("__APPLE__", 1);
    def("__MACH__", 1);
    // N3220 §6.10.10.1p2 reserves the predefined namespace. Clang also exposes
    // these unreserved spellings on Darwin in C, so select those in its profile.
    if (!c23 || compatibility == ast::Compatibility::clang) {
      for (std::string_view os : {"DRIVERKIT", "EMBEDDED", "FIRMWARE", "IOS", "IPHONE", "LINUX", "MACCATALYST", "NANO",
                                  "SIMULATOR", "TV", "UEFI", "UIKITFORMAC", "UNIX", "VISION", "WATCH", "WIN32", "WINDOWS"})
        def(std::format("TARGET_OS_{}", os), 0);
      def("TARGET_OS_MAC", 1);
      def("TARGET_OS_OSX", 1);
    }
    if (!version.empty()) {
      const u32 encoded = version.darwin_min_required_macro();
      def("__ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__", encoded);
      def("__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__", encoded);
    }
  }
  if (t.object_format == ast::ObjectFormat::elf) def("__ELF__", 1);
  if (t.operating_system == ast::OperatingSystem::linux_) {
    if (env == ast::TargetEnvironment::ycxx) {
      def("__ycxx_linux__", 1);
    } else {
      def("__gnu_linux__", 1);
      if (!version.empty()) {
        def("__YCXX_TARGET_GLIBC_MAJOR__", version.major);
        def("__YCXX_TARGET_GLIBC_MINOR__", version.minor);
        if (version.patch != 0) def("__YCXX_TARGET_GLIBC_PATCH__", version.patch);
      }
    }
    for (std::string_view macro : {"__linux", "__linux__", "__unix", "__unix__"})
      def(macro, 1);
  }
  if (t.operating_system == ast::OperatingSystem::wasi) {
    def("__wasi__", 1);
    def("__wasip1__", 1);
  }
  if (!c23 && (t.operating_system == ast::OperatingSystem::linux_ || t.object_format == ast::ObjectFormat::wasm)) {
    // GCC 16 and Clang 23 define _GNU_SOURCE for C++ on Linux and WebAssembly, hosted or not
    // (#1914, #2549). Every -fcompat mode: the name is reserved ([lex.name]).
    def("_GNU_SOURCE", 1);
  }
  if (t.no_math_errno) def("__NO_MATH_ERRNO__", 1);
  def("__USER_LABEL_PREFIX__", t.object_format == ast::ObjectFormat::macho ? "_" : "");
  if (t.architecture == ast::Architecture::aarch64) {
    def("__aarch64__", 1);
    if (darwin) {
      def("__arm64", 1);
      def("__arm64__", 1);
    }
  }
  if (t.architecture == ast::Architecture::x86_64) {
    for (std::string_view macro : {"__amd64", "__amd64__", "__x86_64", "__x86_64__"}) def(macro, 1);
  }
  if (t.architecture == ast::Architecture::wasm32 || t.architecture == ast::Architecture::wasm64) {
    def("__wasm", 1);
    def("__wasm__", 1);
    if (t.architecture == ast::Architecture::wasm32) {
      def("__wasm32", 1);
      def("__wasm32__", 1);
    } else {
      def("__wasm64", 1);
      def("__wasm64__", 1);
    }
    for (std::string_view macro : {"__wasm_bulk_memory__", "__wasm_bulk_memory_opt__", "__wasm_multivalue__",
                                   "__wasm_mutable_globals__", "__wasm_nontrapping_fptoint__",
                                   "__wasm_reference_types__", "__wasm_sign_ext__"})
      def(macro, 1);
    if (!c23) {
      // C still lacks the frontend support these extensions advertise (#3423).
      def("__FLOAT128__", 1);
      def("__BITINT_MAXWIDTH__", 128);
      for (std::string_view macro : {"__GCC_HAVE_SYNC_COMPARE_AND_SWAP_1", "__GCC_HAVE_SYNC_COMPARE_AND_SWAP_2",
                                     "__GCC_HAVE_SYNC_COMPARE_AND_SWAP_4", "__GCC_HAVE_SYNC_COMPARE_AND_SWAP_8"})
        def(macro, 1);
    }
  }
  if (t.pointer_size == 4 && t[Builtin::int_].size == 4 && t[Builtin::long_].size == 4) {
    def("_ILP32", 1);
    def("__ILP32__", 1);
  }
  if (t.pointer_size == 8 && t[Builtin::long_].size == 8) {
    def("_LP64", 1);
    def("__LP64__", 1);
  }
  def("__ORDER_LITTLE_ENDIAN__", 1234);
  def("__ORDER_BIG_ENDIAN__", 4321);
  def("__ORDER_PDP_ENDIAN__", 3412);
  def("__BYTE_ORDER__", "__ORDER_LITTLE_ENDIAN__");
  def("__LITTLE_ENDIAN__", 1);
  def("__CHAR_BIT__", 8);
  def("__BOOL_WIDTH__", 1);
  def("__POINTER_WIDTH__", 8 * t.pointer_size);
  def("__BIGGEST_ALIGNMENT__", t[Builtin::long_double].align > t[Builtin::long_long].align ? t[Builtin::long_double].align
                                                                                            : t[Builtin::long_long].align);
  if (!t.char_signed) def("__CHAR_UNSIGNED__", 1);
  // Sizes.
  def("__SIZEOF_SHORT__", t[Builtin::short_].size);
  def("__SIZEOF_INT__", t[Builtin::int_].size);
  def("__SIZEOF_LONG__", t[Builtin::long_].size);
  def("__SIZEOF_LONG_LONG__", t[Builtin::long_long].size);
  // GCC's and Clang's name for "__int128 is available" (docs/EXTENSIONS.md, #1172).
  if (!c23 && t.has(Builtin::int128)) def("__SIZEOF_INT128__", t[Builtin::int128].size);
  def("__SIZEOF_POINTER__", t.pointer_size);
  def("__SIZEOF_FLOAT__", t[Builtin::float_].size);
  def("__SIZEOF_DOUBLE__", t[Builtin::double_].size);
  def("__SIZEOF_LONG_DOUBLE__", t[Builtin::long_double].size);
  def("__SIZEOF_SIZE_T__", t[t.size_type].size);
  def("__SIZEOF_PTRDIFF_T__", t[t.ptrdiff_type].size);
  def("__SIZEOF_WCHAR_T__", t[Builtin::wchar_t_].size);
  def("__SIZEOF_WINT_T__", t[t.wint_type].size);
  // Limits and widths of the standard integer types.
  def("__SCHAR_MAX__", max_of(Builtin::signed_char));
  def("__SHRT_MAX__", max_of(Builtin::short_));
  def("__SHRT_WIDTH__", bits(Builtin::short_));
  def("__INT_MAX__", max_of(Builtin::int_));
  def("__INT_WIDTH__", bits(Builtin::int_));
  def("__LONG_MAX__", max_of(Builtin::long_));
  def("__LONG_WIDTH__", bits(Builtin::long_));
  def("__LONG_LONG_MAX__", max_of(Builtin::long_long));
  def("__LLONG_WIDTH__", bits(Builtin::long_long));
  // The typedefs' types, limits, widths and formats.
  auto typedef_family = [&](std::string_view name, Builtin b, bool width, bool min) {
    def(std::format("__{}_TYPE__", name), type_name(b));
    def(std::format("__{}_MAX__", name), max_of(b));
    if (width) def(std::format("__{}_WIDTH__", name), bits(b));
    if (min) {
      auto value = ast::is_standard_unsigned(b) ? std::format("0{}", suffix(b)) : std::format("(-__{}_MAX__ - 1)", name);
      def(std::format("__{}_MIN__", name), value);
    }
  };
  typedef_family("WCHAR", t.wchar_underlying, true, true);
  typedef_family("WINT", t.wint_type, true, true);
  if (ast::is_standard_unsigned(t.wint_type)) def("__WINT_UNSIGNED__", 1);
  typedef_family("SIG_ATOMIC", t.sig_atomic_type, true, true);
  typedef_family("SIZE", t.size_type, true, false);
  typedef_family("PTRDIFF", t.ptrdiff_type, true, false);
  typedef_family("INTMAX", t.intmax_type, true, false);
  typedef_family("UINTMAX", unsigned_of(t.intmax_type), true, false);
  typedef_family("INTPTR", t.intptr_type, true, false);
  typedef_family("UINTPTR", unsigned_of(t.intptr_type), true, false);
  def("__CHAR16_TYPE__", type_name(t.char16_underlying));
  def("__CHAR32_TYPE__", type_name(t.char32_underlying));
  auto formats = [&](std::string_view name, Builtin b) {
    std::string_view m = length_modifier(b);
    if (ast::is_standard_unsigned(b)) {
      for (char c : {'o', 'u', 'x', 'X'}) out += std::format("#define __{}_FMT{}__ \"{}{}\"\n", name, c, m, c);
    } else {
      for (char c : {'d', 'i'}) out += std::format("#define __{}_FMT{}__ \"{}{}\"\n", name, c, m, c);
    }
  };
  formats("SIZE", t.size_type);
  formats("PTRDIFF", t.ptrdiff_type);
  formats("INTMAX", t.intmax_type);
  formats("UINTMAX", unsigned_of(t.intmax_type));
  formats("INTPTR", t.intptr_type);
  formats("UINTPTR", unsigned_of(t.intptr_type));
  // glibc uses the spaced form. Clang mode uses Clang's compact replacement list.
  const std::string_view paste = compatibility == ast::Compatibility::clang ? "##" : " ## ";
  for (Builtin b : t.exact_width_int_types) {
    auto n = bits(b);
    for (Builtin x : {b, unsigned_of(b)}) {
      std::string_view u = ast::is_standard_unsigned(x) ? "U" : "";
      for (std::string_view kind : {"", "_LEAST", "_FAST"}) {
        std::string name = std::format("{}INT{}{}", u, kind, n);
        def(std::format("__{}_TYPE__", name), type_name(x));
        def(std::format("__{}_MAX__", name), max_of(x));
        if (!kind.empty()) def(std::format("__{}_WIDTH__", name), bits(x));
        formats(name, x);
      }
      std::string c = std::format("{}INT{}", u, n);
      def(std::format("__{}_C_SUFFIX__", c), suffix(x));
      std::string_view s = suffix(x);
      if (s.empty()) out += std::format("#define __{}_C(c) c\n", c);
      else out += std::format("#define __{}_C(c) c{}{}\n", c, paste, s);
    }
  }
  for (auto [name, b] : {std::pair{"INTMAX", t.intmax_type}, {"UINTMAX", unsigned_of(t.intmax_type)}}) {
    def(std::format("__{}_C_SUFFIX__", name), suffix(b));
    out += std::format("#define __{}_C(c) c{}{}\n", name, paste, suffix(b));
  }
  // Limits for standard floating types and supported extended formats.
  def("__FLT_RADIX__", 2);
  // FLT_EVAL_METHOD ([cfloat.syn], C 5.2.4.2.2): every target evaluates in the operands' own type.
  def("__FLT_EVAL_METHOD__", 0);
  if (ast::shape_of(t[Builtin::float_].format).precision <= 53) float_family(out, "FLT", t[Builtin::float_].format, "F");
  if (ast::shape_of(t[Builtin::double_].format).precision <= 53) float_family(out, "DBL", t[Builtin::double_].format, "");
  float_family(out, "LDBL", t[Builtin::long_double].format, "L");
  def("__DECIMAL_DIG__", "__LDBL_DECIMAL_DIG__");
  if (!c23) {
    if (t.has(Builtin::float16)) float_family(out, "FLT16", t[Builtin::float16].format, "F16", true);
    if (ast::supports_extended_float(Builtin::float32, compatibility) && t.has(Builtin::float32))
      float_family(out, "FLT32", t[Builtin::float32].format, "F32");
    if (ast::supports_extended_float(Builtin::float64, compatibility) && t.has(Builtin::float64))
      float_family(out, "FLT64", t[Builtin::float64].format, "F64");
  }
  return out;
}

std::string target_macros(const ast::Target& t, ast::Compatibility compatibility,
                          ast::TargetEnvironment env, ast::TargetVersion version) {
  return target_macros_for(t, compatibility, env, version, /*c23=*/false);
}

}  // namespace ycxx::pp

export namespace ycxx::pp {

// `__cpp_exceptions` 199711L, as GCC and Clang define it, on a target whose header matrix and driver
// suite pass at least as much with it as without, in a unit with exceptions (#2050): Linux. arm64
// Darwin waits for its landing pads (#1930). Every -fcompat mode has the same value.
bool exceptions_macro(const ast::Target& t, bool exceptions) {
  return exceptions && t.operating_system == ast::OperatingSystem::linux_;
}

// `__cpp_rtti` 199711L and `__GXX_RTTI` 1, as GCC and Clang define them, in a unit with RTTI: the
// header matrix and driver suite pass at least as much with them as without (#3748). Every
// -fcompat mode and target has the same answer.
bool rtti_macros(bool rtti) { return rtti; }

}  // namespace ycxx::pp

namespace ycxx::pp {

std::string predefined_text_for(const ast::Target& t, bool freestanding, u8 pic, ast::Compatibility compatibility,
                                bool exceptions, bool rtti, bool c23) {
  std::string s;
  auto def = [&](std::string_view name, auto value) { s += std::format("#define {} {}\n", name, value); };
  def("__ycxx__", 1);
  def("__ycxx_major__", version_major);
  def("__ycxx_minor__", version_minor);
  def("__ycxx_patchlevel__", version_patch);
  // The GNU dialect, at the version Clang claims (#229): the SDK's headers test `__GNUC__` for a
  // supported compiler, and the GNU extensions their `__GNUC__` paths use are in
  // docs/EXTENSIONS.md. libycxx tells ycxx from GCC by `__ycxx__`, which it tests first.
  def("__GNUC__", 4);
  def("__GNUC_MINOR__", 2);
  def("__GNUC_PATCHLEVEL__", 1);
  const bool gnu_atomic32 = t.supports(ast::NativeOperation::gnu_atomic32);
  if (gnu_atomic32) {
    def("__ATOMIC_RELAXED", 0);
    def("__ATOMIC_CONSUME", 1);
    def("__ATOMIC_ACQUIRE", 2);
    def("__ATOMIC_RELEASE", 3);
    def("__ATOMIC_ACQ_REL", 4);
    def("__ATOMIC_SEQ_CST", 5);
  }
  if (!c23 && gnu_atomic32) {
    // GCC's and Clang's answers for libycxx's ATOMIC_*_LOCK_FREE: 2 where
    // `__atomic_always_lock_free` is true for the type's size, 0 otherwise. Not
    // `__GCC_HAVE_SYNC_COMPARE_AND_SWAP_*` or `__GCC_ATOMIC_TEST_AND_SET_TRUEVAL`, which promise
    // built-ins ycxx does not have (`__sync_*`, `__atomic_test_and_set`; docs/compatibility.toml).
    auto lock_free = [&](std::string_view name, std::uint64_t size) {
      def(std::format("__GCC_ATOMIC_{}_LOCK_FREE", name), t.gnu_atomic_width(size) ? 2 : 0);
    };
    for (auto [name, b] : {std::pair{"BOOL", Builtin::bool_}, {"CHAR", Builtin::char_}, {"CHAR8_T", Builtin::char8_t_},
                           {"CHAR16_T", Builtin::char16_t_}, {"CHAR32_T", Builtin::char32_t_},
                           {"WCHAR_T", Builtin::wchar_t_}, {"SHORT", Builtin::short_}, {"INT", Builtin::int_},
                           {"LONG", Builtin::long_}, {"LLONG", Builtin::long_long}})
      lock_free(name, t[b].size);
    lock_free("POINTER", t.pointer_size);
  }
  if (c23) {
    // GCC 16 and Clang 23 expose the ISO dialect to system headers
    // independently of pedantic diagnostics and hostedness (#4708).
    def("__STRICT_ANSI__", 1);
    // Mandatory C23 macros (N3220 §6.10.10.2).
    def("__STDC__", 1);
    def("__STDC_VERSION__", "202311L");
    def("__STDC_UTF_16__", 1);
    def("__STDC_UTF_32__", 1);
    // Conditional facilities (N3220 §6.10.10.4). Automatic-duration VLAs, C atomics and
    // complex types, and the <threads.h> provider wait for #3422, #3423 and #3424.
    def("__STDC_NO_ATOMICS__", 1);
    def("__STDC_NO_COMPLEX__", 1);
    def("__STDC_NO_THREADS__", 1);
    // This opts out of automatic-duration VLAs only; variably modified types are still required.
    def("__STDC_NO_VLA__", 1);
  } else {
    // [cpp.predefined]/1 and config.tex at tests/draft/PINS. GCC 16 and Clang 23 use 202400L.
    def("__cplusplus", compatibility == ast::Compatibility::spec ? "202603L" : "202400L");
  }
  def("__STDC_EMBED_NOT_FOUND__", 0);
  def("__STDC_EMBED_FOUND__", 1);
  def("__STDC_EMBED_EMPTY__", 2);
  def("__STDC_HOSTED__", freestanding ? 0 : 1);
  if (const int level = t.always_pic ? 2 : pic; level != 0) {
    def("__PIC__", level);
    def("__pic__", level);
  }
  if (!c23) {
    def("__STDCPP_DEFAULT_NEW_ALIGNMENT__", std::format("{}UL", t.default_new_alignment));
    if (t.threads) def("__STDCPP_THREADS__", 1);
    // [cpp.predefined]/2: advertise the extended types the compiler and target support.
    if (ast::supports_extended_float(Builtin::float32, compatibility) && t.has(Builtin::float32))
      def("__STDCPP_FLOAT32_T__", 1);
    if (ast::supports_extended_float(Builtin::float64, compatibility) && t.has(Builtin::float64))
      def("__STDCPP_FLOAT64_T__", 1);
    for (const FeatureMacro& m : feature_macros) def(m.name, m.value);
    if (exceptions_macro(t, exceptions)) def("__cpp_exceptions", "199711L");
    if (rtti_macros(rtti)) {
      def("__cpp_rtti", "199711L");
      def("__GXX_RTTI", 1);
    }
  }
  return s;
}

}  // namespace ycxx::pp

export namespace ycxx::pp {

// Preserve the C++ entry point used by the preprocessor and embedding clients.
std::string predefined_text(const ast::Target& t, bool freestanding, u8 pic, ast::Compatibility compatibility,
                            bool exceptions, bool rtti, std::optional<ast::TargetEnvironment> env = std::nullopt,
                            ast::TargetVersion version = {}) {
  return predefined_text_for(t, freestanding, pic, compatibility, exceptions, rtti, /*c23=*/false) +
         target_macros(t, compatibility, env.value_or(ast::default_environment(t)), version);
}

// The C23 text of `<built-in>` for its target and compatibility profile.
std::string c23_predefined_text(const ast::Target& t, bool freestanding, u8 pic, ast::Compatibility compatibility,
                                std::optional<ast::TargetEnvironment> env = std::nullopt,
                                ast::TargetVersion version = {}) {
  return predefined_text_for(t, freestanding, pic, compatibility, /*exceptions=*/false, /*rtti=*/false, /*c23=*/true) +
         target_macros_for(t, compatibility, env.value_or(ast::default_environment(t)), version, /*c23=*/true);
}

}  // namespace ycxx::pp
