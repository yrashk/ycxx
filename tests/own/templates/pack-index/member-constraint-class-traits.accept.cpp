// #2106: the issue's reduction. Instantiating Tup<int> leaves the member template's
// requires-clause, and its out-of-range `T...[1]`, for satisfaction ([temp.inst]/17), so the
// class's records are complete for the trait.
template <class... T> struct Tup {
  template <class U1, class U2>
    requires(sizeof...(T) == 2) && __is_assignable(T...[1]&, const U2&)
  void assign(const U1&, const U2&) {}
  int x;
};
static_assert(__is_nothrow_destructible(Tup<int>));
int main() {}
