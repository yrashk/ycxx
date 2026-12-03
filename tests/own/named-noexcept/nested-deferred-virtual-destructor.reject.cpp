// XFAIL: gcc GCC 16 accepts an implicit destructor completed before the base's deferred specification.
// The implicit destructor of a class completed inside its enclosing class is potentially throwing
// and overrides a virtual destructor whose specification, named after it, is non-throwing
// ([class.mem.general]/8, [except.spec]/8). See docs/compatibility.toml.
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
  static constexpr bool dtor_ok = true;
};
