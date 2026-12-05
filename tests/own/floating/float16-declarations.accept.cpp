// #351: `_Float16`, the binary16 extended floating-point type ([basic.extended.fp]), names a type
// where the target has binary16, as GCC and Clang accept it in C++ (docs/EXTENSIONS.md). The
// macOS SDK's math.h declares functions of it. Overload resolution picks the exact match
// ([over.ics.rank]). Its values, conversions and arithmetic are not there yet (#351).
template <class T, class U> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;

extern _Float16 fabs_half(_Float16);
extern "C" _Float16 c_half(_Float16, int);
typedef _Float16 half;
using half_pointer = const _Float16*;

static_assert(sizeof(_Float16) == 2 && alignof(_Float16) == 2);
static_assert(!same<_Float16, float> && !same<_Float16, short> && same<half, _Float16>);
static_assert(same<const _Float16, _Float16 const> && same<half_pointer, half const*>);

struct S {
  char c;
  _Float16 h;
};
static_assert(sizeof(S) == 4 && alignof(S) == 2);

_Float16* p;
static_assert(same<decltype(fabs_half(*p)), _Float16>);

char g(_Float16);
short g(float);
long g(double);
static_assert(same<decltype(g(*p)), char>);
static_assert(same<decltype(g(1.0f)), short>);
static_assert(same<decltype(g(1.0)), long>);
