// Complete-class contexts of a nested class include every enclosing class ([class.mem.general]/8):
// default arguments of nested class members (including constructors, member templates, multi-level
// nesting, and nested classes used as by-value fields of their enclosing class) can name later
// members of enclosing classes.

struct Ordinary {
  struct Nested {
    static constexpr int from_val(int x = later) { return x; }
    static constexpr int from_fn(int x = helper()) { return x; }
    static constexpr int from_enum(int x = int(E::v)) { return x; }
    static constexpr int from_size(int x = int(sizeof(Ordinary))) { return x; }
    template<class T>
    static constexpr int from_tmpl(int x = tmpl<T>() + Ordinary::tmpl<T>()) {
      return x;
    }
    int v;
    constexpr Nested(int x = later) : v(x) {}
  };
  int pad = 0;
  static constexpr int later = 10;
  static constexpr int helper() { return 20; }
  enum class E { v = 30 };
  template<class T>
  static constexpr int tmpl() {
    return int(sizeof(T));
  }
};

static_assert(Ordinary::Nested::from_val() == 10);
static_assert(Ordinary::Nested::from_fn() == 20);
static_assert(Ordinary::Nested::from_enum() == 30);
static_assert(Ordinary::Nested::from_size() == int(sizeof(Ordinary)));
static_assert(Ordinary::Nested::from_tmpl<int>() == 2 * int(sizeof(int)));
static_assert(Ordinary::Nested().v == 10);

// By-value field of nested type forces the nested class's layout before the enclosing class finishes.
struct WithField {
  struct Nested {
    static constexpr int get(int x = later + 1) { return x; }
    int v;
    constexpr Nested(int x = later) : v(x) {}
  };
  Nested n;
  static constexpr int later = 42;
};

static_assert(WithField::Nested::get() == 43);
static_assert(WithField().n.v == 42);

// Multi-level nesting, both with and without by-value fields.
struct MultiField {
  struct Mid {
    struct Deep {
      static constexpr int get(int x = mid_val + outer_val) { return x; }
    };
    Deep d;
    static constexpr int mid_val = 7;
  };
  Mid m;
  static constexpr int outer_val = 100;
};

static_assert(MultiField::Mid::Deep::get() == 107);

struct MultiLazy {
  struct Mid {
    struct Deep {
      static constexpr int get(int x = mid_val + outer_val) { return x; }
    };
    static constexpr int mid_val = 8;
  };
  static constexpr int outer_val = 200;
};

static_assert(MultiLazy::Mid::Deep::get() == 208);

// Enclosing class default argument calling a nested class's earlier default argument.
struct OuterCallsNested {
  struct Nested {
    static constexpr int g(int x = later) { return x; }
  };
  static constexpr int f(int x = Nested::g()) { return x; }
  static constexpr int later = 55;
};

static_assert(OuterCallsNested::f() == 55);

// Class template with a by-value nested class field.
template<class T>
struct OuterTField {
  struct Nested {
    static constexpr int get(int x = later + int(sizeof(T))) { return x; }
    int v;
    constexpr Nested(int x = later) : v(x) {}
  };
  Nested n;
  static constexpr int later = 300;
};

static_assert(OuterTField<int>::Nested::get() == 300 + int(sizeof(int)));
static_assert(OuterTField<int>().n.v == 300);

// Nested class inside a local class.
constexpr int local_nested() {
  struct Local {
    struct Nested {
      static constexpr int get(int x = later) { return x; }
    };
    enum { later = 9 };
  };
  return Local::Nested::get();
}

static_assert(local_nested() == 9);
