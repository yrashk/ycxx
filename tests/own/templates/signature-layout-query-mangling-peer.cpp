// The peer of signature-layout-query-mangling.run.cpp: it declares the test's function templates
// and calls the specializations the test instantiates.
#include <cstddef>
template <std::size_t N>
struct rep_impl {
  static constexpr std::size_t size = N;
};
template <>
struct rep_impl<4> {
  using type = unsigned;
  static constexpr std::size_t size = 4;
};
template <>
struct rep_impl<8> {
  using type = unsigned long long;
  static constexpr std::size_t size = 8;
};
template <class V>
using rep = typename rep_impl<sizeof(V)>::type;
template <class V>
using box = rep_impl<sizeof(V)>;
template <class V>
using abox = rep_impl<alignof(V)>;

template <class V>
V from_rep(rep<V> r) noexcept;
template <class V>
rep<V> to_rep(const V& v) noexcept;
template <class V>
std::size_t direct(rep_impl<sizeof(V)> r) noexcept;
template <class V>
std::size_t aligned(rep_impl<alignof(V)> r) noexcept;
template <class V>
std::size_t through_box(box<V> r) noexcept;
template <class V>
std::size_t through_abox(abox<V> r) noexcept;
// A comparison over the query (#1748's operators), `gt st <type> <literal>`.
template <class V>
std::size_t compared(rep_impl<(sizeof(V) > 2)> r) noexcept;
template <class V>
std::size_t deduced(V, rep_impl<sizeof(V)> r) noexcept;

int peer() {
  if (from_rep<int>(3u) != 3 || to_rep(4) != 4u || to_rep(5LL) != 5ull) return 11;
  if (direct<int>(rep_impl<4>()) != 4 || direct<double>(rep_impl<8>()) != 8) return 12;
  if (aligned<int>(rep_impl<4>()) != 5 || through_box<long long>(rep_impl<8>()) != 10) return 13;
  if (through_abox<int>(rep_impl<4>()) != 7 || deduced(2, rep_impl<4>()) != 8) return 14;
  if (compared<int>(rep_impl<1>()) != 7) return 15;
  return 0;
}
