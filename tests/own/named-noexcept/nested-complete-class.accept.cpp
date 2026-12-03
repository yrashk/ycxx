// Nested class exception specifications are complete-class contexts of every enclosing class
// ([class.mem.general]/8), including when the nested class is used as a by-value field and its
// destructor's noexcept affects the enclosing class's implicit destructor.

struct Ordinary {
  struct CtorOnly {
    CtorOnly() noexcept(ctor_ok);
  };
  struct Nested {
    void f() noexcept(flag);
    ~Nested() noexcept(dtor_ok);
  };
  static constexpr bool ctor_ok = true;
  static constexpr bool flag = true;
  static constexpr bool dtor_ok = false;
};

static_assert(noexcept(Ordinary::CtorOnly()));
static_assert(noexcept(static_cast<Ordinary::Nested*>(nullptr)->f()));
static_assert(!noexcept(static_cast<Ordinary::Nested*>(nullptr)->~Nested()));

struct WithFieldThrowing {
  struct Nested {
    ~Nested() noexcept(dtor_ok);
    void f() noexcept(flag);
  };
  Nested n;
  static constexpr bool dtor_ok = false;
  static constexpr bool flag = true;
};

static_assert(!noexcept(WithFieldThrowing()));
static_assert(noexcept(static_cast<WithFieldThrowing::Nested*>(nullptr)->f()));

struct WithFieldNonThrowing {
  struct Nested {
    ~Nested() noexcept(dtor_ok);
  };
  Nested n;
  static constexpr bool dtor_ok = true;
};

static_assert(noexcept(WithFieldNonThrowing()));

struct Multi {
  struct Mid {
    struct Deep {
      void f() noexcept(mid_flag && outer_flag);
    };
    Deep d;
    static constexpr bool mid_flag = true;
  };
  Mid m;
  static constexpr bool outer_flag = true;
};

static_assert(noexcept(static_cast<Multi::Mid::Deep*>(nullptr)->f()));
