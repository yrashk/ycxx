// CHECKS: nonzero-base-offset xvalue-object-identity base-mutation rvalue-overload
// CHECKS: cv-object-identity private-base-access
#include "../coverage-checks.h"
// [expr.static.cast], [conv.ptr], [class.access.base] (#199).
struct Lead {
    int tag;
};

struct Base {
    int value;
};

struct Derived : Lead, Base {
    int other;
};

int calls;

Base&& get_base(Base& base) {
    ++calls;
    return static_cast<Base&&>(base);
}

int category(Derived&) { return 1; }
int category(Derived&&) { return 2; }

class PrivateDerived : Lead, Base {
public:
    static bool check(PrivateDerived& object) {
        ::Base& base = object;
        PrivateDerived&& alias = static_cast<PrivateDerived&&>(static_cast<::Base&&>(base));
        return &alias == &object;
    }
};

using Coverage = ycxx_test::Checks<6>;

int exercise(Coverage& checks) {
    Derived object{};
    Base* base = &object;
    if (checks.fail_if("nonzero-base-offset", static_cast<void*>(base) == static_cast<void*>(&object)))
      return 1;

    Derived&& alias = static_cast<Derived&&>(get_base(*base));
    if (checks.fail_if("xvalue-object-identity", &alias != &object || calls != 1))
      return 2;
    alias.value = 17;
    alias.other = 23;
    if (checks.fail_if("base-mutation", base->value != 17 || object.other != 23))
      return 3;
    if (checks.fail_if("rvalue-overload", category(static_cast<Derived&&>(get_base(*base))) != 2 || calls != 2))
      return 4;

    const Base& const_base = *base;
    const volatile Derived&& cv_alias =
        static_cast<const volatile Derived&&>(static_cast<const Base&&>(const_base));
    if (checks.fail_if("cv-object-identity", &cv_alias != &object))
      return 5;

    PrivateDerived private_object{};
    if (checks.fail_if("private-base-access", !PrivateDerived::check(private_object)))
      return 6;
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
