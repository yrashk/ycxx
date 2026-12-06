// #2077 item 5, #218: trivial copyability with special members that are constrained or overloaded
// within one kind ([special]/6, [class.prop]/1). Each eligible copy or move operation must be
// trivial; an unsatisfied or less constrained declaration counts for nothing. The kinds that some
// declaration satisfies are where GCC 16, Clang 23 and the draft agree; a kind with no satisfied
// declaration is in docs/compatibility.toml (trivially-copyable-unsatisfied-kind).
template <class T> constexpr bool assignable = __is_assignable(T&, const T&);
template <class T> constexpr bool const_assignable = __is_assignable(const T&, const T&);
template <class T> concept small = sizeof(T) <= 4;
template <class T> concept tiny = small<T> && sizeof(T) == 1;

// std::pair's shape: constrained user-provided assignments, and const-qualified ones that scalars
// do not satisfy.
template <class A, class B> struct Pair {
  A a;
  B b;
  Pair(const Pair&) = default;
  Pair(Pair&&) = default;
  Pair& operator=(const Pair& p) requires(assignable<A> && assignable<B>) { a = p.a; b = p.b; return *this; }
  const Pair& operator=(const Pair&) const requires(const_assignable<A> && const_assignable<B>) { return *this; }
  Pair& operator=(Pair&& p) requires(assignable<A> && assignable<B>) { a = p.a; b = p.b; return *this; }
  const Pair& operator=(Pair&&) const requires(const_assignable<A> && const_assignable<B>) { return *this; }
};
static_assert(!__is_trivially_copyable(Pair<int, int>));
static_assert(!__is_trivially_copyable(Pair<const char*, const char*>));

// Subobjects: the implicit operations select the eligible assignment.
struct Holder { Pair<int, int> p; };
static_assert(!__is_trivially_copyable(Holder));
static_assert(!__is_trivially_copyable(Holder[2]));
struct Derived : Pair<long, char> { Derived(const Derived&) = default; };
static_assert(!__is_trivially_copyable(Derived));

// A satisfied defaulted copy assignment beside a more constrained deleted one.
template <class T> struct Guarded {
  T v;
  Guarded& operator=(const Guarded&) requires small<T> = default;
  Guarded& operator=(const Guarded&) requires tiny<T> = delete;
};
static_assert(__is_trivially_copyable(Guarded<int>));
// For char the deleted one is more constrained, and deleted: no copy assignment is eligible, and
// the trivial constructors decide.
static_assert(__is_trivially_copyable(Guarded<char>));

// A user-provided copy constructor beside a defaulted one, selected when satisfied.
template <class T> struct Picky {
  T v;
  Picky(const Picky&) requires small<T> {}
  Picky(const Picky&) = default;
};
static_assert(!__is_trivially_copyable(Picky<int>));
static_assert(__is_trivially_copyable(Picky<long long>));

// A user-provided copy assignment beside a more constrained defaulted one.
template <class T> struct Refined {
  int x;
  Refined& operator=(const Refined&) requires small<T> { return *this; }
  Refined& operator=(const Refined&) requires tiny<T> = default;
};
static_assert(__is_trivially_copyable(Refined<char>));
static_assert(!__is_trivially_copyable(Refined<int>));

// A defaulted copy assignment beside a const-qualified user-provided one.
template <class T> struct Qualified {
  int x;
  Qualified& operator=(const Qualified&) = default;
  const Qualified& operator=(const Qualified&) const requires small<T> { return *this; }
};
static_assert(!__is_trivially_copyable(Qualified<int>));
static_assert(__is_trivially_copyable(Qualified<long long>));

// Prospective destructors ([class.dtor]/4).
template <class T> struct Destroy {
  ~Destroy() requires small<T> {}
  ~Destroy() = default;
};
static_assert(!__is_trivially_copyable(Destroy<int>));
static_assert(__is_trivially_copyable(Destroy<long long>));
