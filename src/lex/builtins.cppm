// Type-trait built-ins recognized by the parser (DECISIONS §1.2, docs/EXTENSIONS.md).
// The preprocessor uses each entry's advertisement flag for libycxx's `__has_builtin` probes.
export module ycxx.lex:builtins;

import std;

export namespace ycxx::lex {

enum class TypeTrait : std::uint8_t {
  // Predicates: a `bool` prvalue.
  is_same, is_void, is_integral, is_floating_point, is_arithmetic, is_enum, is_scoped_enum, is_class,
  is_union, is_pointer, is_member_pointer, is_member_object_pointer, is_member_function_pointer,
  is_reference, is_lvalue_reference, is_rvalue_reference, is_array, is_bounded_array,
  is_unbounded_array, is_function, is_object, is_const, is_volatile, is_empty, is_aggregate,
  is_polymorphic, is_abstract, is_final, has_virtual_destructor,
  // Transformations: a type.
  remove_cv, remove_const, remove_volatile, remove_cvref, remove_reference_t, remove_pointer,
  add_pointer, add_lvalue_reference, add_rvalue_reference, remove_extent, remove_all_extents, decay,
  underlying_type,
  // Predicates with bounded support.
  is_trivially_copyable, is_constructible, is_nothrow_constructible, is_trivially_constructible,
  is_assignable, is_nothrow_assignable, is_trivially_assignable,
  is_convertible, is_nothrow_convertible,
  is_base_of, is_virtual_base_of, is_pointer_interconvertible_base_of, is_layout_compatible,
  is_destructible,
  is_nothrow_destructible,
  is_trivially_destructible,
  reference_converts_from_temporary, reference_constructs_from_temporary,
  is_standard_layout,
  is_implicit_lifetime,
  has_unique_object_representations,
  // Queries returning the target size type.
  array_rank,
  // Deprecated predicates with bounded support.
  is_trivial, is_pod,
};

struct TypeTraitInfo {
  std::string_view name;
  TypeTrait trait;
  std::uint8_t arity;  // required type arguments
  bool transforms;     // produces a type rather than a value
  bool advertised = true;
  bool variadic = false;
  bool replay_dependent = false;  // the fixed-arity parser retains the written argument
};

inline constexpr std::array type_traits{
    TypeTraitInfo{.name = "__array_rank", .trait = TypeTrait::array_rank, .arity = 1,
                  .transforms = false, .replay_dependent = true},
    TypeTraitInfo{"__is_same", TypeTrait::is_same, 2, false},
    TypeTraitInfo{"__is_void", TypeTrait::is_void, 1, false},
    TypeTraitInfo{"__is_integral", TypeTrait::is_integral, 1, false},
    TypeTraitInfo{"__is_floating_point", TypeTrait::is_floating_point, 1, false},
    TypeTraitInfo{"__is_arithmetic", TypeTrait::is_arithmetic, 1, false},
    TypeTraitInfo{"__is_enum", TypeTrait::is_enum, 1, false},
    TypeTraitInfo{"__is_scoped_enum", TypeTrait::is_scoped_enum, 1, false},
    TypeTraitInfo{"__is_class", TypeTrait::is_class, 1, false},
    TypeTraitInfo{"__is_union", TypeTrait::is_union, 1, false},
    TypeTraitInfo{"__is_pointer", TypeTrait::is_pointer, 1, false},
    TypeTraitInfo{"__is_member_pointer", TypeTrait::is_member_pointer, 1, false},
    TypeTraitInfo{"__is_member_object_pointer", TypeTrait::is_member_object_pointer, 1, false},
    TypeTraitInfo{"__is_member_function_pointer", TypeTrait::is_member_function_pointer, 1, false},
    TypeTraitInfo{"__is_reference", TypeTrait::is_reference, 1, false},
    TypeTraitInfo{"__is_lvalue_reference", TypeTrait::is_lvalue_reference, 1, false},
    TypeTraitInfo{"__is_rvalue_reference", TypeTrait::is_rvalue_reference, 1, false},
    TypeTraitInfo{"__is_array", TypeTrait::is_array, 1, false},
    TypeTraitInfo{"__is_bounded_array", TypeTrait::is_bounded_array, 1, false},
    TypeTraitInfo{"__is_unbounded_array", TypeTrait::is_unbounded_array, 1, false},
    TypeTraitInfo{"__is_function", TypeTrait::is_function, 1, false},
    TypeTraitInfo{"__is_object", TypeTrait::is_object, 1, false},
    TypeTraitInfo{"__is_const", TypeTrait::is_const, 1, false},
    TypeTraitInfo{"__is_volatile", TypeTrait::is_volatile, 1, false},
    TypeTraitInfo{.name = "__is_empty", .trait = TypeTrait::is_empty, .arity = 1,
                  .transforms = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_aggregate", .trait = TypeTrait::is_aggregate, .arity = 1,
                  .transforms = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_polymorphic", .trait = TypeTrait::is_polymorphic, .arity = 1,
                  .transforms = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_abstract", .trait = TypeTrait::is_abstract, .arity = 1,
                  .transforms = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_final", .trait = TypeTrait::is_final, .arity = 1,
                  .transforms = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__has_virtual_destructor", .trait = TypeTrait::has_virtual_destructor, .arity = 1,
                  .transforms = false, .replay_dependent = true},
    TypeTraitInfo{"__remove_cv", TypeTrait::remove_cv, 1, true},
    TypeTraitInfo{"__remove_const", TypeTrait::remove_const, 1, true},
    TypeTraitInfo{"__remove_volatile", TypeTrait::remove_volatile, 1, true},
    TypeTraitInfo{"__remove_cvref", TypeTrait::remove_cvref, 1, true},
    TypeTraitInfo{"__remove_reference_t", TypeTrait::remove_reference_t, 1, true},
    TypeTraitInfo{"__remove_reference", TypeTrait::remove_reference_t, 1, true},  // GCC's spelling
    TypeTraitInfo{"__remove_pointer", TypeTrait::remove_pointer, 1, true},
    TypeTraitInfo{"__add_pointer", TypeTrait::add_pointer, 1, true},
    TypeTraitInfo{"__add_lvalue_reference", TypeTrait::add_lvalue_reference, 1, true},
    TypeTraitInfo{"__add_rvalue_reference", TypeTrait::add_rvalue_reference, 1, true},
    TypeTraitInfo{"__remove_extent", TypeTrait::remove_extent, 1, true},
    TypeTraitInfo{"__remove_all_extents", TypeTrait::remove_all_extents, 1, true},
    TypeTraitInfo{"__decay", TypeTrait::decay, 1, true},
    TypeTraitInfo{"__underlying_type", TypeTrait::underlying_type, 1, true},
    TypeTraitInfo{.name = "__builtin_is_implicit_lifetime", .trait = TypeTrait::is_implicit_lifetime, .arity = 1,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__has_unique_object_representations", .trait = TypeTrait::has_unique_object_representations,
                  .arity = 1, .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_standard_layout", .trait = TypeTrait::is_standard_layout, .arity = 1,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_trivially_copyable", .trait = TypeTrait::is_trivially_copyable, .arity = 1,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_trivial", .trait = TypeTrait::is_trivial, .arity = 1,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_pod", .trait = TypeTrait::is_pod, .arity = 1,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{"__is_constructible", TypeTrait::is_constructible, 1, false, false, true},
    TypeTraitInfo{"__is_nothrow_constructible", TypeTrait::is_nothrow_constructible, 1, false, false, true},
    TypeTraitInfo{"__is_trivially_constructible", TypeTrait::is_trivially_constructible, 1, false, false, true},
    TypeTraitInfo{.name = "__is_assignable", .trait = TypeTrait::is_assignable, .arity = 2,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_nothrow_assignable", .trait = TypeTrait::is_nothrow_assignable, .arity = 2,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_trivially_assignable", .trait = TypeTrait::is_trivially_assignable, .arity = 2,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_convertible", .trait = TypeTrait::is_convertible, .arity = 2,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_nothrow_convertible", .trait = TypeTrait::is_nothrow_convertible, .arity = 2,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_base_of", .trait = TypeTrait::is_base_of, .arity = 2,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__builtin_is_virtual_base_of", .trait = TypeTrait::is_virtual_base_of, .arity = 2,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_pointer_interconvertible_base_of", .trait = TypeTrait::is_pointer_interconvertible_base_of,
                  .arity = 2, .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_layout_compatible", .trait = TypeTrait::is_layout_compatible, .arity = 2,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_destructible", .trait = TypeTrait::is_destructible, .arity = 1,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_nothrow_destructible", .trait = TypeTrait::is_nothrow_destructible, .arity = 1,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__is_trivially_destructible", .trait = TypeTrait::is_trivially_destructible, .arity = 1,
                  .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__reference_converts_from_temporary", .trait = TypeTrait::reference_converts_from_temporary,
                  .arity = 2, .transforms = false, .advertised = false, .replay_dependent = true},
    TypeTraitInfo{.name = "__reference_constructs_from_temporary", .trait = TypeTrait::reference_constructs_from_temporary,
                  .arity = 2, .transforms = false, .advertised = false, .replay_dependent = true},
};

constexpr const TypeTraitInfo* type_trait(std::string_view name) {
  for (const TypeTraitInfo& t : type_traits)
    if (t.name == name) return &t;
  return nullptr;
}
// The GNU built-in functions ycxx implements (docs/EXTENSIONS.md). For the floating builtins
// from `<math.h>`, `type` is the type they take and give: 'f' float, 'd' double, 'l' long
// double. `__builtin_inf*` and `__builtin_huge_val*` are +infinity, `__builtin_nan*(s)` the quiet
// NaN whose payload `s` spells (as `strtoull` reads it), `__builtin_fabs*(x)` |x|.
// `__builtin_nansl("")` is recognized separately from the quiet NaN builtins.
// `__builtin_isnan`, `__builtin_issignaling` and `__builtin_signbit` (`fp_*`) are type-generic:
// they classify a binary32 or binary64 operand of its own floating type, as do `__builtin_isinf`,
// `__builtin_isfinite`, `__builtin_isnormal` and `__builtin_fpclassify`, whose operand is its last
// argument. `__builtin_isgreater` and the other `<math.h>` comparison macros (`fp_is*` comparisons)
// compare two operands in their common type, without the invalid exception for a NaN.
// `__builtin_ctzg`, `__builtin_clzg`, `__builtin_popcountg`, `__builtin_parityg`, `__builtin_ffsg`
// and `__builtin_clrsbg` are type-generic over the integer types (sema's `builtin_call`).
// A `library` builtin `__builtin_f` is the C library's function `f`, and calls it; its signature is
// sema's (`sema::library_functions`). `__builtin_operator_new(args)` and
// `__builtin_operator_delete(args)` call the replaceable global `operator new` or `operator delete`
// that overload resolution selects for `args` ([new.delete]). `__builtin_return_address(n)` and
// `__builtin_frame_address(n)` read the frame records of the calling function and the `n` frames
// above it; `n` is a constant expression.
// `__builtin_coro_done`, `__builtin_coro_resume`, `__builtin_coro_destroy` and
// `__builtin_coro_promise` (`coro_*`) read a coroutine frame's header, which ycxx shares with GCC
// and Clang (sema's `builtin_coro_call`).
enum class BuiltinFunction : std::uint8_t {
  fabs, inf, huge_val, nan, addressof, strlen, library, trap, unreachable, constant_p, add_overflow, mul_overflow,
  source_line, source_file, source_function, source_location, ctzg, nansl, ctz, atomic, clzll, operator_new, operator_delete, ctzll, clz,
  fp_isnan, fp_issignaling, fp_signbit, clzg, popcountg, parityg, ffsg, clrsbg,
  fp_isinf, fp_isfinite, fp_isnormal, fp_classify,
  fp_isgreater, fp_isgreaterequal, fp_isless, fp_islessequal, fp_islessgreater, fp_isunordered, clear_padding,
  popcount, popcountl, popcountll, clzl, ctzl, bswap16, bswap32, bswap64, wasm_memory_size, wasm_memory_grow, complex,
  return_address, frame_address,
  coro_done, coro_resume, coro_destroy, coro_promise, sub_overflow, launder,
};

enum class AtomicBuiltin : std::uint8_t {
  load, store, exchange, compare_exchange, fetch_add, add_fetch, fetch_sub, sub_fetch,
  fetch_and, and_fetch, fetch_or, or_fetch, fetch_xor, xor_fetch, fence, signal_fence, always_lock_free,
};

inline constexpr std::string_view builtin_line_name = "__builtin_LINE";
inline constexpr std::string_view builtin_file_name = "__builtin_FILE";
inline constexpr std::string_view builtin_source_location_name = "__builtin_source_location";
struct BuiltinFunctionInfo {
  std::string_view name;
  BuiltinFunction function;
  char type = 0;
  bool advertised = true;
  AtomicBuiltin atomic_op = AtomicBuiltin::load;  // only for BuiltinFunction::atomic
};
inline constexpr std::array builtin_functions{
    BuiltinFunctionInfo{"__builtin_addressof", BuiltinFunction::addressof},
    BuiltinFunctionInfo{"__builtin_launder", BuiltinFunction::launder},
    BuiltinFunctionInfo{"__builtin_fabsf", BuiltinFunction::fabs, 'f'},
    BuiltinFunctionInfo{"__builtin_fabs", BuiltinFunction::fabs, 'd'},
    BuiltinFunctionInfo{"__builtin_fabsl", BuiltinFunction::fabs, 'l'},
    BuiltinFunctionInfo{"__builtin_inff", BuiltinFunction::inf, 'f'},
    BuiltinFunctionInfo{"__builtin_inf", BuiltinFunction::inf, 'd'},
    BuiltinFunctionInfo{"__builtin_infl", BuiltinFunction::inf, 'l'},
    BuiltinFunctionInfo{"__builtin_huge_valf", BuiltinFunction::huge_val, 'f'},
    BuiltinFunctionInfo{"__builtin_huge_val", BuiltinFunction::huge_val, 'd'},
    BuiltinFunctionInfo{"__builtin_huge_vall", BuiltinFunction::huge_val, 'l'},
    BuiltinFunctionInfo{"__builtin_nanf", BuiltinFunction::nan, 'f'},
    BuiltinFunctionInfo{"__builtin_nan", BuiltinFunction::nan, 'd'},
    BuiltinFunctionInfo{"__builtin_nanl", BuiltinFunction::nan, 'l'},
    BuiltinFunctionInfo{"__builtin_nansl", BuiltinFunction::nansl, 'l', false},
    BuiltinFunctionInfo{"__builtin_strlen", BuiltinFunction::strlen},
    BuiltinFunctionInfo{"__builtin_ctz", BuiltinFunction::ctz},
    BuiltinFunctionInfo{"__builtin_ctzg", BuiltinFunction::ctzg},
    BuiltinFunctionInfo{"__builtin_clzg", BuiltinFunction::clzg},
    BuiltinFunctionInfo{"__builtin_popcountg", BuiltinFunction::popcountg},
    BuiltinFunctionInfo{"__builtin_clear_padding", BuiltinFunction::clear_padding},
    BuiltinFunctionInfo{"__builtin_coro_done", BuiltinFunction::coro_done},
    BuiltinFunctionInfo{"__builtin_coro_resume", BuiltinFunction::coro_resume},
    BuiltinFunctionInfo{"__builtin_coro_destroy", BuiltinFunction::coro_destroy},
    BuiltinFunctionInfo{"__builtin_coro_promise", BuiltinFunction::coro_promise},
    BuiltinFunctionInfo{"__builtin_parityg", BuiltinFunction::parityg},
    BuiltinFunctionInfo{"__builtin_ffsg", BuiltinFunction::ffsg},
    BuiltinFunctionInfo{"__builtin_clrsbg", BuiltinFunction::clrsbg},
    BuiltinFunctionInfo{"__builtin_clzll", BuiltinFunction::clzll},
    BuiltinFunctionInfo{"__builtin_clzl", BuiltinFunction::clzl},
    BuiltinFunctionInfo{"__builtin_clz", BuiltinFunction::clz},
    BuiltinFunctionInfo{"__builtin_ctzll", BuiltinFunction::ctzll},
    BuiltinFunctionInfo{"__builtin_ctzl", BuiltinFunction::ctzl},
    BuiltinFunctionInfo{"__builtin_popcount", BuiltinFunction::popcount},
    BuiltinFunctionInfo{"__builtin_popcountl", BuiltinFunction::popcountl},
    BuiltinFunctionInfo{"__builtin_popcountll", BuiltinFunction::popcountll},
    BuiltinFunctionInfo{"__builtin_bswap16", BuiltinFunction::bswap16},
    BuiltinFunctionInfo{"__builtin_bswap32", BuiltinFunction::bswap32},
    BuiltinFunctionInfo{"__builtin_bswap64", BuiltinFunction::bswap64},
    BuiltinFunctionInfo{"__builtin_wasm_memory_size", BuiltinFunction::wasm_memory_size},
    BuiltinFunctionInfo{"__builtin_wasm_memory_grow", BuiltinFunction::wasm_memory_grow},
    BuiltinFunctionInfo{"__builtin_complex", BuiltinFunction::complex},
    BuiltinFunctionInfo{"__builtin_isnan", BuiltinFunction::fp_isnan},
    BuiltinFunctionInfo{"__builtin_issignaling", BuiltinFunction::fp_issignaling},
    BuiltinFunctionInfo{"__builtin_signbit", BuiltinFunction::fp_signbit},
    BuiltinFunctionInfo{"__builtin_isinf", BuiltinFunction::fp_isinf},
    BuiltinFunctionInfo{"__builtin_isfinite", BuiltinFunction::fp_isfinite},
    BuiltinFunctionInfo{"__builtin_isnormal", BuiltinFunction::fp_isnormal},
    BuiltinFunctionInfo{"__builtin_fpclassify", BuiltinFunction::fp_classify},
    BuiltinFunctionInfo{"__builtin_isgreater", BuiltinFunction::fp_isgreater},
    BuiltinFunctionInfo{"__builtin_isgreaterequal", BuiltinFunction::fp_isgreaterequal},
    BuiltinFunctionInfo{"__builtin_isless", BuiltinFunction::fp_isless},
    BuiltinFunctionInfo{"__builtin_islessequal", BuiltinFunction::fp_islessequal},
    BuiltinFunctionInfo{"__builtin_islessgreater", BuiltinFunction::fp_islessgreater},
    BuiltinFunctionInfo{"__builtin_isunordered", BuiltinFunction::fp_isunordered},
    BuiltinFunctionInfo{"__builtin_memchr", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_memcmp", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_memcpy", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_memmove", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_memset", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_strchr", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_strcmp", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_strpbrk", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_strrchr", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_strstr", BuiltinFunction::library},
    // The C library's <math.h> functions for float, double and long double (#1625).
    BuiltinFunctionInfo{"__builtin_acosf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_acos", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_acosl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_acoshf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_acosh", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_acoshl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_asinf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_asin", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_asinl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_asinhf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_asinh", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_asinhl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_atanf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_atan", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_atanl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_atan2f", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_atan2", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_atan2l", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_atanhf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_atanh", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_atanhl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_cbrtf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_cbrt", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_cbrtl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_ceilf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_ceil", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_ceill", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_copysignf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_copysign", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_copysignl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_cosf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_cos", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_cosl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_coshf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_cosh", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_coshl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_erff", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_erf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_erfl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_erfcf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_erfc", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_erfcl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_expf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_exp", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_expl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_exp2f", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_exp2", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_exp2l", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_expm1f", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_expm1", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_expm1l", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_fdimf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_fdim", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_fdiml", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_floorf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_floor", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_floorl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_fmaf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_fma", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_fmal", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_fmaxf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_fmax", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_fmaxl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_fminf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_fmin", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_fminl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_fmodf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_fmod", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_fmodl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_frexpf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_frexp", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_frexpl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_hypotf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_hypot", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_hypotl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_ilogbf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_ilogb", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_ilogbl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_ldexpf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_ldexp", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_ldexpl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_lgammaf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_lgamma", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_lgammal", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_llrintf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_llrint", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_llrintl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_llroundf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_llround", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_llroundl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_logf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_log", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_logl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_log10f", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_log10", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_log10l", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_log1pf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_log1p", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_log1pl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_log2f", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_log2", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_log2l", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_logbf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_logb", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_logbl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_lrintf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_lrint", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_lrintl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_lroundf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_lround", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_lroundl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_modff", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_modf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_modfl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_nearbyintf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_nearbyint", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_nearbyintl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_nextafterf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_nextafter", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_nextafterl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_nexttowardf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_nexttoward", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_nexttowardl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_powf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_pow", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_powl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_remainderf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_remainder", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_remainderl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_remquof", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_remquo", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_remquol", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_rintf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_rint", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_rintl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_roundf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_round", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_roundl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_scalblnf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_scalbln", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_scalblnl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_scalbnf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_scalbn", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_scalbnl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_sinf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_sin", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_sinl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_sinhf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_sinh", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_sinhl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_sqrtf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_sqrt", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_sqrtl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_tanf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_tan", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_tanl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_tanhf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_tanh", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_tanhl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_tgammaf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_tgamma", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_tgammal", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_truncf", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_trunc", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_truncl", BuiltinFunction::library},
    BuiltinFunctionInfo{"__builtin_trap", BuiltinFunction::trap},
    BuiltinFunctionInfo{"__builtin_return_address", BuiltinFunction::return_address},
    BuiltinFunctionInfo{"__builtin_frame_address", BuiltinFunction::frame_address},
    BuiltinFunctionInfo{"__builtin_unreachable", BuiltinFunction::unreachable},
    BuiltinFunctionInfo{"__builtin_operator_new", BuiltinFunction::operator_new},
    BuiltinFunctionInfo{"__builtin_operator_delete", BuiltinFunction::operator_delete},
    BuiltinFunctionInfo{.name = "__builtin_constant_p", .function = BuiltinFunction::constant_p, .advertised = false},
    BuiltinFunctionInfo{.name = "__builtin_add_overflow", .function = BuiltinFunction::add_overflow, .advertised = false},
    BuiltinFunctionInfo{.name = "__builtin_mul_overflow", .function = BuiltinFunction::mul_overflow, .advertised = false},
    BuiltinFunctionInfo{.name = "__builtin_sub_overflow", .function = BuiltinFunction::sub_overflow, .advertised = false},
    BuiltinFunctionInfo{builtin_line_name, BuiltinFunction::source_line},
    BuiltinFunctionInfo{builtin_file_name, BuiltinFunction::source_file},
    BuiltinFunctionInfo{"__builtin_FUNCTION", BuiltinFunction::source_function},
    BuiltinFunctionInfo{builtin_source_location_name, BuiltinFunction::source_location},
    BuiltinFunctionInfo{.name = "__atomic_load_n", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::load},
    BuiltinFunctionInfo{.name = "__atomic_store_n", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::store},
    BuiltinFunctionInfo{.name = "__atomic_exchange_n", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::exchange},
    BuiltinFunctionInfo{.name = "__atomic_compare_exchange_n", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::compare_exchange},
    BuiltinFunctionInfo{.name = "__atomic_fetch_add", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::fetch_add},
    BuiltinFunctionInfo{.name = "__atomic_add_fetch", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::add_fetch},
    BuiltinFunctionInfo{.name = "__atomic_fetch_sub", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::fetch_sub},
    BuiltinFunctionInfo{.name = "__atomic_sub_fetch", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::sub_fetch},
    BuiltinFunctionInfo{.name = "__atomic_fetch_and", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::fetch_and},
    BuiltinFunctionInfo{.name = "__atomic_and_fetch", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::and_fetch},
    BuiltinFunctionInfo{.name = "__atomic_fetch_or", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::fetch_or},
    BuiltinFunctionInfo{.name = "__atomic_or_fetch", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::or_fetch},
    BuiltinFunctionInfo{.name = "__atomic_fetch_xor", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::fetch_xor},
    BuiltinFunctionInfo{.name = "__atomic_xor_fetch", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::xor_fetch},
    BuiltinFunctionInfo{.name = "__atomic_thread_fence", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::fence},
    BuiltinFunctionInfo{.name = "__atomic_signal_fence", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::signal_fence},
    BuiltinFunctionInfo{.name = "__atomic_always_lock_free", .function = BuiltinFunction::atomic,
                        .atomic_op = AtomicBuiltin::always_lock_free},
};
inline constexpr std::string_view builtin_prefix = "__builtin_";
// The C library function a `library` builtin calls.
constexpr std::string_view library_function_name(const BuiltinFunctionInfo& b) { return b.name.substr(builtin_prefix.size()); }
constexpr const BuiltinFunctionInfo* builtin_function(std::string_view name) {
  for (const BuiltinFunctionInfo& b : builtin_functions)
    if (b.name == name) return &b;
  return nullptr;
}

// The variadic builtins have their own argument grammar: va_arg takes a type-id.
enum class VaBuiltin : std::uint8_t { start, legacy_start, arg, copy, end };

constexpr std::optional<VaBuiltin> va_builtin(std::string_view name) {
  using enum VaBuiltin;
  if (name == "__builtin_c23_va_start") return start;
  if (name == "__builtin_va_start") return legacy_start;
  if (name == "__builtin_va_arg") return arg;
  if (name == "__builtin_va_copy") return copy;
  if (name == "__builtin_va_end") return end;
  return std::nullopt;
}

// The GNU built-in functions the SDK's and libycxx's headers call and ycxx does not have yet
// (docs/EXTENSIONS.md, #248): a call of one is diagnosed as not supported, its arguments skipped.
// Any other `__builtin_` name is an ordinary name, undeclared unless declared, so a
// requires-expression probing it is unsatisfied ([expr.prim.req]).
inline constexpr std::array<std::string_view, 2> lacking_builtins{
    "__builtin_alloca", "__builtin_expect",
};
constexpr bool lacking_builtin(std::string_view name) { return std::ranges::contains(lacking_builtins, name); }

// A built-in with a type operand and a member designator rather than a call argument list.
inline constexpr std::string_view builtin_offsetof_name = "__builtin_offsetof";
inline constexpr std::string_view builtin_bit_cast_name = "__builtin_bit_cast";
// An expression and a type-id: GCC's and Clang's element-wise vector conversion (docs/EXTENSIONS.md).
inline constexpr std::string_view builtin_convertvector_name = "__builtin_convertvector";

// The built-in templates ycxx implements (docs/EXTENSIONS.md): Clang's
// `__make_integer_seq<Seq, T, N>`, `Seq<T, 0, …, N-1>`, which libycxx's `make_integer_sequence`
// uses when `__has_builtin` says it exists.
inline constexpr std::array<std::string_view, 1> builtin_templates{"__make_integer_seq"};
constexpr bool builtin_template(std::string_view name) { return std::ranges::contains(builtin_templates, name); }

// The first spelling of `t`, Clang's where GCC spells it differently.
constexpr const TypeTraitInfo& type_trait_info(TypeTrait t) {
  for (const TypeTraitInfo& i : type_traits)
    if (i.trait == t) return i;
  return type_traits[0];
}

}  // namespace ycxx::lex
