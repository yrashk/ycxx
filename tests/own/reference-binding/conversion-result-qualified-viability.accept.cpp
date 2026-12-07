// XFAIL: clang Clang 23.1.6 keeps the qualifier-dropping overload and diagnoses the call (#2957).
// [dcl.init.ref]/5.4.1 and [over.ics.ref]: the selected conversion result must support the binding.
namespace rvalue {
int pick(int&&);
long pick(...);

struct ConstResult { operator const int&&() const; };
struct VolatileResult { operator volatile int&&() const; };
struct Promotion { operator short() const; };
const int&& direct();

static_assert(__is_same(decltype(pick(ConstResult{})), long));
static_assert(__is_same(decltype(pick(VolatileResult{})), long));
static_assert(__is_same(decltype(pick(direct())), long));
static_assert(__is_same(decltype(pick(Promotion{})), int));

int qualified(const int&&);
long qualified(...);
static_assert(__is_same(decltype(qualified(ConstResult{})), int));
}

namespace lvalue {
int pick(const int&);
long pick(...);

struct VolatileLvalue { operator volatile int&() const; };
struct VolatileXvalue { operator volatile int&&() const; };
volatile int& direct();

static_assert(__is_same(decltype(pick(VolatileLvalue{})), long));
static_assert(__is_same(decltype(pick(VolatileXvalue{})), long));
static_assert(__is_same(decltype(pick(direct())), long));
}

namespace base {
struct Base {};
struct Derived : Base {};
struct ConstXvalue { operator const Derived&&() const; };
struct ConstPrvalue { operator const Derived() const; };
struct Xvalue { operator Derived&&() const; };

int pick(Base&&);
long pick(...);
static_assert(__is_same(decltype(pick(ConstXvalue{})), long));
static_assert(__is_same(decltype(pick(ConstPrvalue{})), long));
static_assert(__is_same(decltype(pick(Xvalue{})), int));
}
