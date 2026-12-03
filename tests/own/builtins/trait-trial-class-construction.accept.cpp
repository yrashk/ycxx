// [meta.unary.prop], [over.match.ctor]: `T t(declval<Args>()...);` selects the constructor,
// implicit, defaulted or a template, in a class template specialization too; the nothrow
// trait reads its exception specification and the destructor's.
template <class T> struct A {
  A() = default;
  constexpr A(const A&) noexcept = default;
};
template <class T> struct B {
  constexpr B() noexcept {}
  template <class U> constexpr B(const B<U>&) noexcept {}
};
template <class T> struct Throws {
  Throws();
  Throws(const Throws&);
  template <class U> Throws(const Throws<U>&) noexcept;
};
struct Deleted {
  Deleted() = default;
  Deleted(const Deleted&) = delete;
};
struct Private {
  Private() = default;
private:
  Private(const Private&);
};
struct ThrowingDestructor {
  ThrowingDestructor(int) noexcept;
  ~ThrowingDestructor() noexcept(false);
};
struct DeletedDestructor { ~DeletedDestructor() = delete; };
static_assert(__is_nothrow_constructible(A<char>, const A<char>&));
static_assert(__is_nothrow_constructible(A<char>));
static_assert(__is_nothrow_constructible(B<char>, const B<char>&));
static_assert(__is_nothrow_constructible(B<char>, const B<int>&));
static_assert(!__is_constructible(B<char>, int));
static_assert(__is_constructible(Throws<char>, const Throws<char>&));
static_assert(!__is_nothrow_constructible(Throws<char>, const Throws<char>&));
static_assert(!__is_nothrow_constructible(Throws<char>));
static_assert(__is_nothrow_constructible(Throws<char>, const Throws<int>&));
static_assert(!__is_constructible(Deleted, const Deleted&));
static_assert(!__is_nothrow_constructible(Deleted, Deleted&&));
static_assert(!__is_constructible(Private, const Private&));
static_assert(__is_constructible(ThrowingDestructor, int));
static_assert(!__is_nothrow_constructible(ThrowingDestructor, int));
static_assert(!__is_constructible(DeletedDestructor));
