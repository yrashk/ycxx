// XFAIL: gcc GCC 16 accepts an implicit destructor completed before the base's deferred specification.
// As nested-deferred-virtual-destructor.reject.cpp, with a namespace-scope class that completes
// while `Outer`'s members are still being declared. Its completion must not settle the override
// check before `Outer` provides the base destructor's specification ([class.mem.general]/8,
// [except.spec]/8). See docs/compatibility.toml.
struct X {
  int i;
};
struct Outer {
  struct Base {
    virtual ~Base() noexcept(dtor_ok);
  };
  struct Throws {
    ~Throws() noexcept(false);
  };
  struct Derived : Base { //! error
    Throws t;
  };
  X x;
  static constexpr bool dtor_ok = true;
};
