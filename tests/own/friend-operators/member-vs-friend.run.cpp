// CHECKS: f-result f-value-2 f-value-2-2 f-value-2-3 f-value-1 m-result-1 m-result-1-2 m-value-1
// CHECKS: m-value-2 m-value-1-2 d d2 inside
#include "../coverage-checks.h"
// #1178, [over.match.oper], [over.match.best]: overload resolution between a member operator
// and a hidden friend; either may be strictly better.
// EXIT: 0
struct FriendBetter {
    int operator~() const { return 1; }
    friend int operator~(FriendBetter&) { return 2; }
    int operator++() const { return 1; }
    friend int operator++(FriendBetter&) { return 2; }
    int operator+=(long) { return 1; }
    friend int operator+=(FriendBetter&, int) { return 2; }
    int operator*=(const FriendBetter&) const { return 1; }
    friend int operator*=(FriendBetter&, const FriendBetter&) { return 2; }
    int operator!() const& { return 1; }
    friend int operator!(FriendBetter&&) { return 2; }
};
struct MemberBetter {
    int operator~() { return 1; }
    friend int operator~(const MemberBetter&) { return 2; }
    int operator--() { return 1; }
    friend int operator--(const MemberBetter&) { return 2; }
    int operator-=(int) { return 1; }
    friend int operator-=(MemberBetter&, double) { return 2; }
    int operator*() && { return 1; }
    friend int operator*(const MemberBetter&) { return 2; }
    int operator&=(const MemberBetter&) { return 1; }
    template <class T> friend int operator&=(MemberBetter&, const T&) { return 2; }
};
struct Base {
    int operator+() const { return 1; }
    int operator|=(int) { return 1; }
};
struct Derived : Base {
    friend int operator+(const Derived&) { return 2; }
    friend int operator|=(Derived&, int) { return 2; }
};
struct Base2 {
    friend int operator!(const Base2&) { return 2; }
    friend int operator^=(Base2&, int) { return 2; }
};
struct Derived2 : Base2 {
    int operator!() const { return 1; }
    int operator^=(int) { return 1; }
};
struct Inside {
    int operator!() const { return 1; }
    // The members of Inside do not hide the friends of another class's operands.
    int use(Base2& b) const { return !b; }
    int operator^=(Inside) { return 1; }
    int use2(Base2& b) const { return b ^= 1; }
};

using Coverage = ycxx_test::Checks<13>;

static int exercise(Coverage& checks) {
    FriendBetter f;
    const FriendBetter& cf = f;
    checks.fail_if("f-result", (~f != 2 || ~cf != 1 || ~FriendBetter{} != 1) ? true : false);
    checks.fail_if("f-value-2", (++f != 2 || ++cf != 1) ? true : false);
    checks.fail_if("f-value-2-2", ((f += 1) != 2 || (f += 1L) != 1) ? true : false);
    checks.fail_if("f-value-2-3", ((f *= f) != 2 || (FriendBetter{} *= f) != 1) ? true : false);
    checks.fail_if("f-value-1", (!f != 1 || !FriendBetter{} != 2) ? true : false);
    MemberBetter m;
    const MemberBetter c{};
    checks.fail_if("m-result-1", (~m != 1 || ~c != 2 || ~MemberBetter{} != 1) ? true : false);
    checks.fail_if("m-result-1-2", (--m != 1 || --c != 2) ? true : false);
    checks.fail_if("m-value-1", ((m -= 1) != 1 || (m -= 1.0) != 2) ? true : false);
    checks.fail_if("m-value-2", (*m != 2 || *MemberBetter{} != 1) ? true : false);
    checks.fail_if("m-value-1-2", ((m &= m) != 1 || (m &= 2) != 2) ? true : false);
    Derived d;
    checks.fail_if("d", (+d != 2 || (d |= 1) != 2) ? true : false);
    Derived2 d2;
    checks.fail_if("d2", (!d2 != 1 || (d2 ^= 1) != 1) ? true : false);
    Base2 b2;
    const int final_status = Inside().use(b2) == 2 && Inside().use2(b2) == 2 ? 0 : 13;
    checks.check("inside", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
