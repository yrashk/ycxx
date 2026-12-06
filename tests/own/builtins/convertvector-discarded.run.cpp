// CHECKS: scalar-convert scalar-shift scalar-lambda dependent-destination
#include "../coverage-checks.h"
// `__builtin_convertvector(e, T)` (a GNU and Clang extension, docs/EXTENSIONS.md) converts a GNU
// vector element-wise. ycxx has no vector types yet (#2800), so libycxx's `<simd>` takes its scalar
// chunks, and its calls of the builtin stay in discarded branches of `if constexpr` in templates.
// Those branches are never instantiated ([stmt.if]), so the builtin only has to parse there, with a
// dependent operand and a dependent destination type, as in `<simd>`.
template<class T, int N>
struct Chunks {
  static constexpr bool is_vector = false;
  using chunk_type = T;
  using element_type = T;
  using wide_type = long;
  T c[N];
};

template<class To, class From>
constexpr To convert(const From& u) {
  if constexpr (To::is_vector && From::is_vector) {
    To r;
    for (int k = 0; k < 4; ++k)
      r.c[k] = __builtin_convertvector(u.c[k], typename To::chunk_type);
    return r;
  } else {
    To r{};
    for (int k = 0; k < 4; ++k)
      r.c[k] = static_cast<typename To::element_type>(u.c[k]);
    return r;
  }
}

template<bool Left, class S>
S shift(const S& a, int n) {
  using C = typename S::chunk_type;
  using W = typename S::wide_type;
  if constexpr (S::is_vector && sizeof(C) < sizeof(int)) {
    auto widen = [n](C x) {
      W w = __builtin_convertvector(x, W);
      if constexpr (Left)
        return __builtin_convertvector(w << n, C);
      else
        return __builtin_convertvector(w >> n, C);
    };
    S r;
    for (int k = 0; k < 4; ++k) r.c[k] = widen(a.c[k]);
    return r;
  } else {
    S r{};
    for (int k = 0; k < 4; ++k) r.c[k] = Left ? C(a.c[k] << n) : C(a.c[k] >> n);
    return r;
  }
}

template<class S>
S divide(const S& a, const S& b) {
  using C = typename S::chunk_type;
  using W = typename S::wide_type;
  auto op = [](C x, C y) -> C {
    if constexpr (S::is_vector)
      return __builtin_convertvector(__builtin_convertvector(x, W) / __builtin_convertvector(y, W), C);
    else
      return x / y;
  };
  S r{};
  for (int k = 0; k < 4; ++k) r.c[k] = op(a.c[k], b.c[k]);
  return r;
}

// Never instantiated: a definition whose operand and destination both depend on T.
template<class T, class U>
U never_used(T x) {
  return __builtin_convertvector(x, U);
}

// A destination that names a template parameter, inside a discarded branch.
template<class U, class T>
U widen_to(T x) {
  if constexpr (sizeof(T) == 100)
    return __builtin_convertvector(x, U);
  else
    return U(x);
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Chunks<short, 4> s{{1, -2, 3, -4}};
  const auto f = convert<Chunks<float, 4>>(s);
  checks.fail_if("scalar-convert", (f.c[0] != 1.0f || f.c[1] != -2.0f || f.c[3] != -4.0f) ? true : false);
  const auto l = shift<true>(s, 2);
  const auto r = shift<false>(Chunks<short, 4>{{16, -16, 8, 4}}, 2);
  checks.fail_if("scalar-shift", (l.c[0] != 4 || l.c[1] != -8 || r.c[0] != 4 || r.c[1] != -4 || r.c[3] != 1) ? true : false);
  const auto q = divide(Chunks<int, 4>{{9, -9, 7, 100}}, Chunks<int, 4>{{3, 3, 2, 10}});
  checks.fail_if("scalar-lambda", (q.c[0] != 3 || q.c[1] != -3 || q.c[2] != 3 || q.c[3] != 10) ? true : false);
  checks.fail_if("dependent-destination", (widen_to<long>(7) != 7L) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
