// CHECKS: optional-initializer-throws optional-normal expected-value-throws expected-error-throws body-throws template-body-throws anonymous-variant-later-member-throws anonymous-variant-normal delegating-body-throws
#include "../coverage-checks.h"
// #203: [except.ctor]/3 destroys each subobject whose initialization completed when a
// constructor's initialization throws, variant members included; [except.ctor]/4 destroys the
// object a delegating constructor completed. A union constructor whose member initializer throws
// destroys nothing: that member's lifetime never began ([class.base.init]). The first shapes are
// libycxx's `optional` and `expected` storage unions (#3714).
// EXIT: 0
// XFAIL: ycxx@darwin-arm64 ycxx's own Mach-O link does not take handler LSDAs yet (#72).
struct in_place_t {};
int made;
int destroyed;
int union_destroyed;

struct Resource {
  int value;
  Resource(int v, bool fail) : value(v) {
    if (fail) throw v;
    ++made;
  }
  Resource(const Resource&) = delete;
  ~Resource() { destroyed += value; }
};

template <class T>
union Storage {
  char empty;
  T val;
  constexpr Storage() noexcept : empty() {}
  template <class... A>
  constexpr explicit Storage(in_place_t, A&&... a) : val(static_cast<A&&>(a)...) {}
  constexpr ~Storage() { ++union_destroyed; }
};

template <class V, class E>
union Either {
  V val;
  E unex;
  template <class... A>
  constexpr explicit Either(in_place_t, A&&... a) : val(static_cast<A&&>(a)...) {}
  template <class... A>
  constexpr Either(int, A&&... a) : unex(static_cast<A&&>(a)...) {}
  constexpr ~Either() { ++union_destroyed; }
};

union BodyThrows {
  Resource r;
  BodyThrows(int v) : r(v, false) { throw -v; }
  ~BodyThrows() { ++union_destroyed; }
};

template <class T>
union BodyThrowsT {
  T r;
  template <class... A>
  BodyThrowsT(A... a) : r(a...) { throw 0; }
  ~BodyThrowsT() { ++union_destroyed; }
};

struct Thrower {
  Thrower(bool fail) {
    if (fail) throw 9;
  }
};

// A variant member of an anonymous union, then a member whose initializer throws.
struct Holder {
  union {
    Resource r;
    int i;
  };
  Thrower t;
  Holder(int v, bool fail) : r(v, false), t(fail) {}
  ~Holder() { r.~Resource(); }
};

union Delegating {
  Resource r;
  Delegating(int v) : r(v, false) {}
  Delegating() : Delegating(3) { throw 1; }
  ~Delegating() {
    r.~Resource();
    ++union_destroyed;
  }
};

using Coverage = ycxx_test::Checks<9>;

// The destructor counts since the last observation, which then resets them.
bool counts(int want_destroyed, int want_union) {
  const bool ok = destroyed == want_destroyed && union_destroyed == want_union;
  destroyed = union_destroyed = 0;
  return ok;
}

int main() {
  Coverage checks;
  int caught = 0;
  try {
    Storage<Resource> s(in_place_t{}, 5, true);
  } catch (int n) {
    caught = n;
  }
  checks.check("optional-initializer-throws", caught == 5 && counts(0, 0));
  {
    Storage<Resource> s(in_place_t{}, 5, false);
    s.val.~Resource();
  }
  checks.check("optional-normal", counts(5, 1));
  caught = 0;
  try {
    Either<Resource, Resource> e(in_place_t{}, 4, true);
  } catch (int n) {
    caught = n;
  }
  checks.check("expected-value-throws", caught == 4 && counts(0, 0));
  caught = 0;
  try {
    Either<Resource, Resource> e(0, 6, true);
  } catch (int n) {
    caught = n;
  }
  checks.check("expected-error-throws", caught == 6 && counts(0, 0));
  caught = 0;
  try {
    BodyThrows b(7);
  } catch (int n) {
    caught = n;
  }
  checks.check("body-throws", caught == -7 && counts(7, 0));
  caught = 1;
  try {
    BodyThrowsT<Resource> b(8, false);
  } catch (int n) {
    caught = n;
  }
  checks.check("template-body-throws", caught == 0 && counts(8, 0));
  caught = 0;
  try {
    Holder h(11, true);
  } catch (int n) {
    caught = n;
  }
  checks.check("anonymous-variant-later-member-throws", caught == 9 && counts(11, 0));
  { Holder h(12, false); }
  checks.check("anonymous-variant-normal", counts(12, 0));
  caught = 0;
  try {
    Delegating d;
  } catch (int n) {
    caught = n;
  }
  checks.check("delegating-body-throws", caught == 1 && counts(3, 1));
  checks.report();
  return checks.passed() && made == 6 ? 0 : 1;
}
