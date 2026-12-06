// FLAGS: -Wunused-variable -Wunused-label

void check(bool flag) {
  int unused_local = 1;  //! warning
  [[maybe_unused]] int marked_local = 2;
  int marked_after [[maybe_unused]] = 3;
  bool used_local = flag;
  {
    int used_local = 4;  //! warning
  }
  if (used_local)
    goto used_label;
unused_label:  //! warning
  ;
used_label:
  ;
  [[maybe_unused]] marked_label:
}

int nested_labels() {
  auto inner = []() {
    goto target;
  target:
    return 2;
  };
target:  //! warning
  return inner();
}

template <typename T>
constexpr T constant(T value) {
  int unused_in_template = 0;  //! warning
  return value;
}

static_assert(constant(7) == 7);

int instantiate_generic() {
  auto probe = []<class T>(T value) {
    T unused_generic = value;  //! warning
    [[maybe_unused]] T marked_generic = value;
    return value + 1;
  };
  return probe(41);
}

int use_nested_class() {
  constexpr int selected = 0;  //! warning
  {
    constexpr int selected = 42;
    struct Local {
      int get() { return selected; }
    };
    return Local{}.get();
  }
}

int name_independent() {
  int _ = 1;
  auto _ = 2;
  return 0;
}
