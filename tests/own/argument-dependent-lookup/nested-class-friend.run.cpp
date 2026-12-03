// A friend function defined in a class nested in a non-template class ([class.friend]/6-7,
// [basic.lookup.argdep]/4, #1277): argument-dependent lookup finds it through the nested class.
struct E {
  struct It {
    int* p;
    friend constexpr It operator+(It i, long n) noexcept { return It{i.p + n}; }
    friend constexpr bool operator==(It a, It b) noexcept { return a.p == b.p; }
    friend int get(It i) { return *i.p; }
  };
  struct Outer {
    struct Inner {
      int v;
      friend int value(Inner x) { return x.v; }
    };
  };
};

namespace n {
struct R {
  struct It {
    int i;
    friend int f(It x) { return x.i; }
  };
};
}

int main() {
  int a[2] = {7, 8};
  E::It i{a};
  if (!((i + 1).p == a + 1)) return 1;
  if (!(i + 1 == E::It{a + 1})) return 2;
  if (get(i + 1) != 8) return 3;
  if (value(E::Outer::Inner{9}) != 9) return 4;
  if (f(n::R::It{6}) != 6) return 5;
  return 0;
}
