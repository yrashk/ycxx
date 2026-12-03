// A template that is never instantiated evaluates no condition that calls a static member
// function of the current instantiation ([temp.dep.constexpr]/2, [stmt.if]/2): the member's
// body is the pattern's, which only a specialization has. A header defining such a class
// template compiles alone, as `<vector>` must (#468).
template <class T>
struct V {
  static consteval bool bitwise() { return sizeof(T) > 1; }
  static constexpr bool moves() { return sizeof(T) < 8; }
  constexpr T* relocate(T* f, T* l, T* d) {
    if constexpr (bitwise()) {
      if !consteval {
        __builtin_memcpy(static_cast<void*>(d), static_cast<const void*>(f), sizeof(T) * (l - f));
        return d + (l - f);
      }
    }
    for (; f != l; ++f, ++d) {
      if constexpr (moves()) *d = static_cast<T&&>(*f);
      else *d = *f;
    }
    return d;
  }
  static constexpr int sized() {
    constexpr bool b = moves();
    static_assert(moves() == b);
    return b;
  }
};

int probe_fn() { return 1; }
