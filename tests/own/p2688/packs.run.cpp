// STDOUT-CHECKS: pack-patterns exact-and-typed-patterns
// P2688R6 §6.6.1: arity-inferred packs in decomposition patterns, structured-binding packs, and
// fixed expansions of enclosing packs.
// FLAGS: -fproposal=p2688r6
// XFAIL: ycxx structured-binding packs (#1924)
// STDOUT: ends:1,4 middle:2 sum:6 arity:3
// STDOUT: exact different typed different
#include <cstdio>
#include <tuple>

template <class Tuple>
void ends(const Tuple& t) {
  match (t) {
    case [auto&& first, ..., auto&& last] => std::printf("ends:%d,%d ", first, last);
  }
  match (t) {
    case [_, auto&& ...middle, _] => std::printf("middle:%zu ", sizeof...(middle));
  }
}

template <class Tuple>
constexpr int sum(const Tuple& t) {
  return match (t) {
    case auto [...elements] => (0 + ... + elements);
  };
}

template <int... Values>
const char* exact(const auto& tup) {
  return match (tup) {
    case [Values...] => "exact";
    case _ => "different";
  };
}

template <typename... Types>
const char* typed(const auto& tup) {
  return match (tup) {
    case [Types...] => "typed";
    case _ => "different";
  };
}

constexpr std::size_t arity(auto value) {
  return match (value) {
    case auto&& [...elements] => sizeof...(elements);
  };
}

int main() {
  ends(std::tuple(1, 2, 3, 4));
  std::printf("sum:%d arity:%zu\n", sum(std::tuple(1, 2, 3)), arity(std::tuple(1, 2, 3)));
  std::printf("%s %s %s %s\n", exact<1, 2>(std::tuple(1, 2)), exact<1, 3>(std::tuple(1, 2)),
              typed<int, double>(std::tuple(1, 2.0)), typed<int, int>(std::tuple(1, 2.0)));
}
