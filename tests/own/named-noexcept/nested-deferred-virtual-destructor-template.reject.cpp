// XFAIL: gcc GCC 16 accepts a potentially-throwing implicit override completed before the base's deferred specification.
// XFAIL: clang Clang 23 accepts it when the derived class is a template specialization.
// The implicit destructor of `Holder<Outer::Base>` is potentially throwing and overrides a
// non-throwing virtual destructor ([class.mem.general]/8, [except.spec]/8). See
// docs/compatibility.toml.
template <class T> struct Holder : T { //! error
  struct Throws {
    ~Throws() noexcept(false);
  } member;
};
struct Outer {
  struct Base {
    virtual ~Base() noexcept(dtor_ok);
  };
  Holder<Base> held;
  static constexpr bool dtor_ok = true;
};
