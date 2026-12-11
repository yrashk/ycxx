// [temp.deduct.type]: a partial specialization deduces the exception specification.
template<class> struct Free {};
template<class R, class... A, bool E> struct Free<R(*)(A...) noexcept(E)> {
  static constexpr bool value = E;
  using Type = R(A...) noexcept(E);
};

template<class> struct Member {};
template<class R, class C, class... A, bool E> struct Member<R(C::*)(A...) const & noexcept(E)> {
  static constexpr bool value = E;
  using Type = R(A...) noexcept(E);
};

struct Receiver {};
static_assert(Free<void(*)() noexcept>::value);
static_assert(!Free<int(*)(int)>::value);
static_assert(__is_same(Free<void(*)() noexcept>::Type, void() noexcept));
static_assert(__is_same(Free<int(*)(int)>::Type, int(int)));
static_assert(Member<void(Receiver::*)() const & noexcept>::value);
static_assert(!Member<int(Receiver::*)(int) const &>::value);
static_assert(__is_same(Member<void(Receiver::*)() const & noexcept>::Type, void() noexcept));
static_assert(__is_same(Member<int(Receiver::*)(int) const &>::Type, int(int)));
