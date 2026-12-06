// CHECKS: from-rep direct aligned through-abox compared arithmetic-argument pick-nonnull peer
#include "../coverage-checks.h"
// A dependent `sizeof(T)` or `alignof(T)` template argument in a function template's signature,
// written directly or through an alias template, as libycxx's `__atomic_from_rep` has it
// (`core/atomic_base.hpp`, #468). It stays value-dependent in the signature
// ([temp.dep.constexpr]/3), and is mangled as the expression `st <type>` or `at <type>`
// (Itanium §5.1.6). The peer, compiled by the oracle, declares the templates and calls the
// specializations this test instantiates, so the names must agree. Substitution evaluates the
// query once the type is concrete, also when the argument is deduced.
// PEER: signature-layout-query-mangling-peer.cpp
// EXIT: 0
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
V from_rep(rep<V> r) noexcept { return static_cast<V>(r); }
template <class V>
rep<V> to_rep(const V& v) noexcept { return static_cast<rep<V>>(v); }
template <class V>
std::size_t direct(rep_impl<sizeof(V)> r) noexcept { return r.size; }
template <class V>
std::size_t aligned(rep_impl<alignof(V)> r) noexcept { return r.size + 1; }
template <class V>
std::size_t through_box(box<V> r) noexcept { return r.size + 2; }
template <class V>
std::size_t through_abox(abox<V> r) noexcept { return r.size + 3; }
// Deduced from the call: `V` from the first parameter, the second checked against `sizeof(V)`.
// A comparison over the query (#1748's operators), `gt st <type> <literal>`.
template <class V>
std::size_t compared(rep_impl<(sizeof(V) > 2)> r) noexcept { return r.size + 6; }
template <class V>
std::size_t deduced(V, rep_impl<sizeof(V)> r) noexcept { return r.size + 4; }
// An operator argument (#1748) in a parameter's type: the instantiated body sees the parameter
// with its substituted type too.
struct Three {
  static constexpr std::size_t value = 3;
};
template <class V>
std::size_t arithmetic_argument(rep_impl<V::value + 1> r) noexcept { return r.size + 5; }

// A `sizeof` default of a non-type template parameter, alone or in an operator.
template <class T, std::size_t N = sizeof(T)>
struct sized {
  static constexpr std::size_t n = N;
};
template <class T, std::size_t N = sizeof(T) + 1>
struct padded {
  static constexpr std::size_t n = N;
};
template <class T, int N = alignof(T)>
int alignment() { return N; }
static_assert(sized<int>::n == 4 && padded<long long>::n == 9);

// `rep<char>` names `rep_impl<1>::type`, which does not exist: a deduction failure
// ([temp.deduct.general]/8), and the other overload is chosen.
template <class V>
int pick(rep<V>*, int) { return 1; }
template <class V>
int pick(void*, long) { return 2; }

int peer();
using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  static_assert(__is_same(decltype(from_rep<int>(0u)), int));
  static_assert(__is_same(decltype(to_rep(1LL)), unsigned long long));
  checks.fail_if("from-rep", (from_rep<int>(7u) != 7 || to_rep(9) != 9u || to_rep(10LL) != 10ull) ? true : false);
  checks.fail_if("direct", (direct<int>(rep_impl<4>()) != 4 || direct<double>(rep_impl<8>()) != 8) ? true : false);
  checks.fail_if("aligned", (aligned<int>(rep_impl<4>()) != 5 || through_box<long long>(rep_impl<8>()) != 10) ? true : false);
  checks.fail_if("through-abox", (through_abox<int>(rep_impl<4>()) != 7 || deduced(1, rep_impl<4>()) != 8) ? true : false);
  checks.fail_if("compared", (compared<int>(rep_impl<1>()) != 7 || compared<char>(rep_impl<0>()) != 6 || alignment<double>() != 8) ? true : false);
  checks.fail_if("arithmetic-argument", (arithmetic_argument<Three>(rep_impl<4>()) != 9) ? true : false);
  checks.fail_if("pick-nonnull", (pick<int>(nullptr, 0) != 1 || pick<char>(nullptr, 0) != 2) ? true : false);
  const int final_status = peer();
  checks.check("peer", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
