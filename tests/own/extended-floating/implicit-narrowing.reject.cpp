// [conv.double]. An implicit conversion from greater rank involving
// an extended floating type is ill-formed.
// XFAIL: clang Clang 23 stops at the unsupported extended type.
using F32 = decltype(0.0f32);
F32 narrow(double value) { return value; } //! error
