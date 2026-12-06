// [basic.extended.fp]. Binary16 is a separate optional type.
// XFAIL: ycxx binary16 values are still unsupported (#351).
using F16 = decltype(1.0f16);
static_assert(sizeof(F16) == 2);
constexpr F16 rounded = 2049.0f16;
static_assert(rounded == 2048.0f16);
