// [meta.unary.prop], [expr.assign]: `declval<T>() = declval<U>()` for pointers and enumerations.
// Built-in assignment needs a modifiable lvalue and does not throw.
enum class Scoped : int { a };
enum Plain { p };
static_assert(__is_nothrow_assignable(const char*&, const char*&&));
static_assert(__is_nothrow_assignable(char*&, char*&&));
static_assert(__is_nothrow_assignable(const char8_t*&, const char8_t*&&));
static_assert(__is_nothrow_assignable(void*&, int*));
static_assert(__is_assignable(const char*&, char*));
static_assert(!__is_assignable(char*&, const char*));
static_assert(!__is_assignable(int*&, void*));
static_assert(!__is_assignable(int* const&, int*));
static_assert(!__is_assignable(int*, int*));
static_assert(!__is_assignable(int*&&, int*));
static_assert(__is_nothrow_assignable(Scoped&, Scoped));
static_assert(!__is_assignable(Scoped&, int));
static_assert(!__is_assignable(Plain&, int));
static_assert(__is_assignable(int&, Plain));
static_assert(__is_assignable(decltype(nullptr)&, decltype(nullptr)));
static_assert(__is_nothrow_assignable(int*&, decltype(nullptr)));
// Built-in assignment is trivial; through a conversion function it is not.
struct ToPointer { operator int*() const; };
static_assert(__is_trivially_assignable(char*&, char*));
static_assert(__is_trivially_assignable(const char*&, char*&));
static_assert(!__is_trivially_assignable(int*, int*));
static_assert(__is_assignable(int*&, ToPointer));
static_assert(!__is_trivially_assignable(int*&, ToPointer));
