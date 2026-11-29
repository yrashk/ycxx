// #1607: [class.mem.general], [except.spec], [class.virtual]:
// Ordinary class member exception specifications are complete-class contexts:
// methods, const/static methods, conversion operators, virtual methods/overrides,
// user-declared and virtual destructors, and matching out-of-class definitions.

struct Methods {
  void f() noexcept(ok);
  void cf() const noexcept(ok) {}
  static void sf() noexcept(ok) {}
  operator int() const noexcept(ok) { return 1; }
  ~Methods() noexcept(ok) {}
  static constexpr bool ok = true;
};
void Methods::f() noexcept(ok) {}

static_assert(noexcept(Methods{}.f()));
static_assert(noexcept(Methods{}.cf()));
static_assert(noexcept(Methods::sf()));
static_assert(noexcept(static_cast<int>(Methods{})));
static_assert(noexcept(Methods{}.~Methods()));

struct VBase {
  virtual void vf() noexcept(ok) {}
  virtual ~VBase() noexcept(ok) {}
  static constexpr bool ok = true;
};

struct VDerived : VBase {
  void vf() noexcept(dok) override {}
  ~VDerived() noexcept(dok) override {}
  static constexpr bool dok = true;
};

static_assert(noexcept(VBase{}.vf()));
static_assert(noexcept(VDerived{}.vf()));

struct NestedLate {
  void f() noexcept(Inner::v == 1) {}
  struct Inner {
    static constexpr int v = 1;
  };
};
static_assert(noexcept(NestedLate{}.f()));

struct DefaultedAssign {
  DefaultedAssign& operator=(const DefaultedAssign&) noexcept(ok) = default;
  static constexpr bool ok = true;
};
static_assert(__is_nothrow_assignable(DefaultedAssign&, const DefaultedAssign&));

