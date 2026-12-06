// [expr.assign], [conv.double]. `E1 op= E2` converts the result of `E1 op E2` back to the
// type of E1. That conversion is ill-formed when it lowers the floating conversion rank and
// either type is extended; between standard floating types it stays implicit.
// XFAIL: clang Clang 23 does not provide extended binary32 or binary64.
using F32 = decltype(0.0f32);
using F64 = decltype(0.0f64);
void extended(F32 x, F64 y) {
  x += 1.0; //! error
  x *= 2.0f;
  x -= 1.0f32;
  y /= 2.0f32;
  y += 1.0;
}
void standard(float f, double d) {
  f += 1.0f64; //! error
  d -= 1.0f64;
  f += 1.0;
}
