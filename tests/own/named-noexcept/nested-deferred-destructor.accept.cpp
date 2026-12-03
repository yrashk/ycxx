// A class completed inside an enclosing class, before that class's members that its subobjects'
// destructor specifications name, takes its implicit destructor's specification once the
// enclosing class is complete ([class.mem.general]/8, [except.spec]/8).

template <class T> struct Holder { T t; };

struct ViaTemplate {
  struct Nested {
    ~Nested() noexcept(dtor_ok);
  };
  Holder<Nested> held;
  static constexpr bool dtor_ok = true;
};

static_assert(noexcept(Holder<ViaTemplate::Nested>()));
static_assert(noexcept(ViaTemplate()));

struct ViaTemplateThrowing {
  struct Nested {
    ~Nested() noexcept(dtor_ok);
  };
  Holder<Nested> held;
  static constexpr bool dtor_ok = false;
};

static_assert(!noexcept(Holder<ViaTemplateThrowing::Nested>()));
static_assert(!noexcept(ViaTemplateThrowing()));

struct ViaBase {
  struct Base {
    ~Base() noexcept(dtor_ok);
  };
  struct Derived : Base {};
  Derived d;
  static constexpr bool dtor_ok = true;
};

static_assert(noexcept(ViaBase::Derived()));
static_assert(noexcept(ViaBase()));

struct ViaBaseThrowing {
  struct Base {
    ~Base() noexcept(dtor_ok);
  };
  struct Derived : Base {};
  Derived d;
  static constexpr bool dtor_ok = false;
};

static_assert(!noexcept(ViaBaseThrowing::Derived()));
static_assert(!noexcept(ViaBaseThrowing()));

struct Defaulted {
  struct Nested {
    ~Nested() noexcept(dtor_ok);
  };
  struct Holder {
    Nested n;
    ~Holder() = default;
  };
  Holder h;
  static constexpr bool dtor_ok = true;
};

static_assert(noexcept(Defaulted::Holder()));
static_assert(noexcept(static_cast<Defaulted::Holder*>(nullptr)->~Holder()));

struct DefaultedThrowing {
  struct Nested {
    ~Nested() noexcept(dtor_ok);
  };
  struct Holder {
    Nested n;
    ~Holder() = default;
  };
  Holder h;
  static constexpr bool dtor_ok = false;
};

static_assert(!noexcept(DefaultedThrowing::Holder()));
static_assert(!noexcept(static_cast<DefaultedThrowing::Holder*>(nullptr)->~Holder()));

struct VirtualBase {
  struct Base {
    virtual ~Base() noexcept(dtor_ok);
  };
  struct Derived : Base {};
  Derived d;
  static constexpr bool dtor_ok = true;
};
// GCC and Clang disagree on whether `VirtualBase::Derived`'s implicit destructor is then
// non-throwing (docs/compatibility.toml); both accept the class.
