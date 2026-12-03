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

int main() {
  WithField wf;
  if (wf.n.v != 40) return 1;
  if (wf.n.get() != 81) return 2;
  if (wf.n.get(3) != 43) return 3;

  Multi multi;
  if (multi.m.d.get() != 105) return 4;
  if (multi.m.d.tmpl<int>() != int(sizeof(int)) + 10) return 5;

  OuterT<int> ot;
  if (ot.n.get() != 200 + int(sizeof(int))) return 6;
  return 0;
}
