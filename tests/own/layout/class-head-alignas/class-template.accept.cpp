// [dcl.align] Class-head alignment of class templates and partial specializations (#303): a
// dependent operand is evaluated for each specialization (libycxx's __empty_array_storage).
template <class T> struct alignas(T) Empty {};
template <class T> struct alignas(T) Empty<const T> { Empty& operator=(const Empty&) = delete; };
struct alignas(8) Wide { char c; };
template <unsigned N> struct alignas(N) Value { int i; };
template <class T> struct alignas(sizeof(T) * 2) Doubled { char c; };
template <class T> struct alignas(4) Fixed { T t; };

static_assert(alignof(Empty<long>) == 8 && sizeof(Empty<long>) == 8);
static_assert(alignof(Empty<char>) == 1 && sizeof(Empty<char>) == 1);
static_assert(alignof(Empty<const short>) == 2 && sizeof(Empty<const short>) == 2);
static_assert(alignof(Empty<Wide>) == 8);
static_assert(alignof(Value<0>) == 4 && alignof(Value<16>) == 16 && sizeof(Value<16>) == 16);
static_assert(alignof(Doubled<int>) == 8 && sizeof(Doubled<int>) == 8);
static_assert(alignof(Fixed<char>) == 4 && sizeof(Fixed<char>) == 4);
