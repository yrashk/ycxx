// CHECKS: wf-n-v wf-n-get-81 wf-n-get-43 multi-m-d-get multi-m-d-tmpl ot-n-get
#include "../coverage-checks.h"
// Runtime verification of nested-class complete-class default arguments ([class.mem.general]/8,
// [dcl.fct.default]): ordinary, by-value deferred field, multi-level nesting, constructors,
// member templates, and class template with by-value nested field.
// EXIT: 0

struct WithField {
  struct Nested {
    int get(int x = later + 1) const { return x + v; }
    int v;
    Nested(int x = later) : v(x) {}
  };
  Nested n;
  static constexpr int later = 40;
};

struct Multi {
  struct Mid {
    struct Deep {
      int get(int x = mid_v + outer_v) const { return x; }
      template<class T>
      int tmpl(int x = Multi::helper<T>()) const {
        return x;
      }
    };
    Deep d;
    static constexpr int mid_v = 5;
  };
  Mid m;
  static constexpr int outer_v = 100;
  template<class T>
  static constexpr int helper() {
    return int(sizeof(T)) + 10;
  }
};

template<class T>
struct OuterT {
  struct Nested {
    int get(int x = later + int(sizeof(T))) const { return x; }
  };
  Nested n;
  static constexpr int later = 200;
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  WithField wf;
  checks.fail_if("wf-n-v", (wf.n.v != 40) ? true : false);
  checks.fail_if("wf-n-get-81", (wf.n.get() != 81) ? true : false);
  checks.fail_if("wf-n-get-43", (wf.n.get(3) != 43) ? true : false);

  Multi multi;
  checks.fail_if("multi-m-d-get", (multi.m.d.get() != 105) ? true : false);
  checks.fail_if("multi-m-d-tmpl", (multi.m.d.tmpl<int>() != int(sizeof(int)) + 10) ? true : false);

  OuterT<int> ot;
  checks.fail_if("ot-n-get", (ot.n.get() != 200 + int(sizeof(int))) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
