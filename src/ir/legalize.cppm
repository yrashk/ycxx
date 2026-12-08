// `legalize`: L2 to L2, expanding the 128-bit operations a target lacks (#1172). `lower` writes
// `i128` operations for every target; here each one the target's `Int128Support` names is kept,
// and every other is expanded:
//   - a value is its two 64-bit halves. A target with 128-bit registers (`values`) keeps values
//     whole, and only an unsupported operation takes them apart (`trunc`, `high`) and joins its
//     result (`pair`); without them, no `i128` value is left;
//   - addition, subtraction and multiplication carry between the halves; bitwise operations,
//     `select` and block arguments go half by half; a shift combines the halves, choosing by the
//     amount's bit 6; a comparison reads the low halves when the high ones are equal;
//   - a load or store is two, low half first (both targets are little-endian);
//   - division, remainder and the floating conversions call the compiler runtime (compiler-rt,
//     libgcc), whose functions take and return 128-bit integers in pairs of 64-bit words (and
//     x87 values as the target's calling convention passes them). A call
//     joins the block's `!state` chain where the operation stood.
// An `f128` (binary128) value stays whole: the target passes, loads and stores it. Its arithmetic,
// comparisons and conversions call the runtime's binary128 ("TFmode") routines, by their names
// in the runtime's documented interface; negation, absolute value and `select` work on its two
// words.
// A function without an `i128` or `f128` value is returned as it is.
export module ycxx.ir.legalize;

import std;
import ycxx.ir;
import ycxx.ir.l2;

namespace ycxx::ir {

// The runtime functions an expansion calls, in the order of `runtime_names`.
export enum class Runtime : std::uint8_t {
  sdiv, udiv, srem, urem,
  f32_to_s128, f64_to_s128, f32_to_u128, f64_to_u128,
  s128_to_f32, s128_to_f64, u128_to_f32, u128_to_f64,
  f80_to_s128, f80_to_u128, s128_to_f80, u128_to_f80,  // x87 (libgcc's XFmode routines)
  // binary128 (TFmode): arithmetic, comparisons (an int compared with zero) and conversions.
  f128_add, f128_sub, f128_mul, f128_div,
  f128_eq, f128_ne, f128_lt, f128_le, f128_gt, f128_ge,
  f32_to_f128, f64_to_f128, f128_to_f32, f128_to_f64,
  f128_to_s32, f128_to_s64, f128_to_s128, f128_to_u32, f128_to_u64, f128_to_u128,
  s32_to_f128, s64_to_f128, s128_to_f128, u32_to_f128, u64_to_f128, u128_to_f128,
};
export constexpr std::array<std::string_view, 42> runtime_names{
    "__divti3",    "__udivti3",   "__modti3",      "__umodti3",     "__fixsfti",     "__fixdfti",
    "__fixunssfti", "__fixunsdfti", "__floattisf", "__floattidf", "__floatuntisf", "__floatuntidf",
    "__fixxfti",   "__fixunsxfti", "__floattixf", "__floatuntixf",
    "__addtf3",    "__subtf3",    "__multf3",      "__divtf3",
    "__eqtf2",     "__netf2",     "__lttf2",       "__letf2",       "__gttf2",       "__getf2",
    "__extendsftf2", "__extenddftf2", "__trunctfsf2", "__trunctfdf2",
    "__fixtfsi",   "__fixtfdi",   "__fixtfti",     "__fixunstfsi",  "__fixunstfdi",  "__fixunstfti",
    "__floatsitf", "__floatditf", "__floattitf",   "__floatunsitf", "__floatunditf", "__floatuntitf"};
static_assert(runtime_names.size() == std::meta::enumerators_of(^^Runtime).size());
export constexpr std::string_view name_of(Runtime r) { return runtime_names[std::to_underlying(r)]; }

// What a target does with 128-bit values itself. The default is nothing: AArch64's and x86-64's
// general registers hold 64 bits.
export struct Int128Support {
  bool values = false;                 // registers hold them: block arguments, constants, `pair`, `high`, width changes
  std::bitset<l2::op_count> ops{};     // and these operations, if `values`
  bool split_f128 = false;             // split f128 into two i64 halves (Wasm has no f128 register)
  bool indirect_128_returns = false;   // 128-bit runtime helpers return via prepended sret ptr -> ()

  bool has(l2::Op op) const {
    if (!values) return false;
    switch (op) {
      case l2::Op::const_: case l2::Op::pair: case l2::Op::high: case l2::Op::trunc:
      case l2::Op::br: case l2::Op::cond_br: case l2::Op::unwind_br: case l2::Op::call: case l2::Op::call_ind:
      case l2::Op::ret: return true;
      default: return ops.test(std::to_underlying(op));
    }
  }
};

// The entity an expansion calls for a runtime function.
export using RuntimeEntity = std::function<EntityId(Runtime)>;

export struct LegalizeError {
  std::optional<NodeId> at;  // the L1 node it came from
  std::string message;
};

// Internal module-unit entry point (keeps the implementation in legalize.cpp without invoking
// std::function across a GCC module-unit boundary).
std::expected<l2::Function, LegalizeError> legalize_impl(l2::Function f, const Int128Support& target,
                                                         EntityId (*resolve)(const void*, Runtime), const void* ctx);

export inline std::expected<l2::Function, LegalizeError> legalize(l2::Function f, const Int128Support& target,
                                                                  const RuntimeEntity& runtime) {
  return legalize_impl(std::move(f), target,
                       [](const void* c, Runtime r) { return (*static_cast<const RuntimeEntity*>(c))(r); }, &runtime);
}

}  // namespace ycxx::ir
