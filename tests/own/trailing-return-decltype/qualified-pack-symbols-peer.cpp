// The oracle's side of qualified-pack-symbols.run.cpp: the declarations alone, so these calls
// name the test's specializations.
namespace n {
struct S { template <class... A> static int call(A...); };
template <class X> struct T { template <class... A> static int call(A...); };
}  // namespace n
struct S { template <class... A> static int call(A... a); };

template <class... A> auto qualified(A... a) -> decltype(S::call(a...));
template <class... A> auto nested(A... a) -> decltype(n::S::call(a...));
template <class... A> auto specialization(A... a) -> decltype(n::T<int>::call(a...));
template <class... A> auto global(A... a) -> decltype(::S::call(0, a...));
template <class... A> auto explicit_(A... a) -> decltype(S::call<A...>(a...));

int peer() {
  return qualified() + qualified(1, 2.0) + nested(1) + specialization(1) + global(1) + explicit_(1, 2);
}
