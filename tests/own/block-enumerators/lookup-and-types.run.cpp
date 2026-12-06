// [basic.scope.pdecl], [basic.scope.block], [dcl.enum]
int main() {
  const int x = 12;
  const int seed = 30;
  int total = 0;
  {
    enum {
      x = x,
      seed = static_cast<short>(x + 1),
      next = __is_same(decltype(seed), short) ? seed + 1 : -100,
      last
    };
    static_assert(x == 12 && next == 14 && last == 15);
    static_assert(__is_enum(decltype(x)) && __is_same(decltype(x), decltype(seed)));
    using OuterEnum = decltype(x);
    {
      enum { x = 12 };
      static_assert(__is_enum(decltype(x)) && !__is_same(decltype(x), OuterEnum));
      total += x;
    }
    {
      enum { x = 19 };
      static_assert(!__is_same(decltype(x), OuterEnum));
      total += x;
    }
    static_assert(__is_same(decltype(x), OuterEnum));
    total += x + seed + next + last;
  }
  static_assert(!__is_enum(decltype(x)) && x == 12 && seed == 30);
  return total == 85 ? 0 : 1;
}
