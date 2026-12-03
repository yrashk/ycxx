// [meta.rel]: `To test() { return declval<From>(); }`. A converting constructor or the result's
// destructor that may throw makes the nothrow trait false, as Clang and GCC count it.
struct Converting { Converting(int) noexcept; };
struct Throwing { Throwing(int); };
struct ThrowingDestructor {
  ThrowingDestructor(int) noexcept;
  ~ThrowingDestructor() noexcept(false);
};
struct Explicit { explicit Explicit(int) noexcept; };
static_assert(__is_nothrow_convertible(int, Converting));
static_assert(__is_convertible(int, Throwing));
static_assert(!__is_nothrow_convertible(int, Throwing));
static_assert(__is_convertible(int, ThrowingDestructor));
static_assert(!__is_nothrow_convertible(int, ThrowingDestructor));
static_assert(!__is_convertible(int, Explicit));
static_assert(__is_nothrow_constructible(Explicit, int));
