// #1607: [class.mem.general], [except.spec], [class.virtual], [over.load]:
// Error cases for ordinary class deferred member exception specifications and
// member template default arguments.

struct VBase {
  virtual void vf() noexcept(ok) {}
  virtual ~VBase() noexcept(ok) {}
  static constexpr bool ok = true;
};

struct BadOverride : VBase {
  void vf() noexcept(dok) override {}  //! error
  static constexpr bool dok = false;
};

struct BadDtor : VBase {
  ~BadDtor() noexcept(dok) override {}  //! error
  static constexpr bool dok = false;
};

struct Redecl {
  void f() noexcept;
  void f() noexcept(ok);  //! error
  static constexpr bool ok = true;
};

struct OutMismatch {
  void f() noexcept(ok);
  static constexpr bool ok = true;
};
void OutMismatch::f() {}  //! error

struct BadDefault {
  template <class T>
  int f(T, int x = missing) { return x; }  //! error
};

struct OutDtorMismatch {
  ~OutDtorMismatch() noexcept(ok);
  static constexpr bool ok = false;
};
OutDtorMismatch::~OutDtorMismatch() noexcept {}  //! error

struct OutDtorOmittedMismatch {
  ~OutDtorOmittedMismatch() noexcept(ok);
  static constexpr bool ok = false;
};
OutDtorOmittedMismatch::~OutDtorOmittedMismatch() {}  //! error

struct ThrowingBase { ~ThrowingBase() noexcept(false) {} };
struct OutDtorOmittedBaseMismatch : ThrowingBase {
  ~OutDtorOmittedBaseMismatch() noexcept(ok);
  static constexpr bool ok = true;
};
OutDtorOmittedBaseMismatch::~OutDtorOmittedBaseMismatch() {}  //! error


