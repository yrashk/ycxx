// [conv.double], [expr.static.cast]. Exercise the two formats through
// ordinary overloaded parameters, returns, runtime arithmetic and explicit narrowing.
// XFAIL: clang Clang 23 does not provide extended binary32 or binary64.
using F32 = decltype(1.0f32);
using F64 = decltype(1.0f64);

F32 round_step(F32 x) { return (x + 1.0f32) - x; }
F64 round_step(F64 x) { return (x + 1.0f64) - x; }
F32 narrow(F64 x) { return static_cast<F32>(x); }

int main() {
  volatile F32 at_f32_limit = 0x1p24f32;
  volatile F64 exact_at_f64 = 0x1p24f64;
  if (round_step(at_f32_limit) != 0.0f32) return 1;
  if (round_step(exact_at_f64) != 1.0f64) return 2;
  return narrow(exact_at_f64 + 1.0f64) != at_f32_limit;
}
