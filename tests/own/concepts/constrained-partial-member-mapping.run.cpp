// #3850: a partial specialization's constraint is checked with its parameter mappings substituted
// where the specialization is named. A mapping that names a member of a class template
// specialization, here `typename rr<T&>::type`, which `rr`'s own partial specialization supplies,
// is formed as in a function template's constraint ([temp.spec.partial.match]/2,
// [temp.constr.normal], [temp.constr.atomic]).
template <class T> struct rr { using type = T; };
template <class T> struct rr<T&> { using type = T; };
template <class T> concept Wide = sizeof(T) == 8;
template <class L> concept WideReferee = Wide<typename rr<L>::type>;

template <class T> constexpr int kind = 0;
template <class T> requires WideReferee<T&> constexpr int kind<T> = 1;

template <class T> struct K { static constexpr int v = 0; };
template <class T> requires Wide<typename rr<T>::type> struct K<T> { static constexpr int v = 2; };

template <class T> struct P { static constexpr int v = 0; };
template <class T> requires WideReferee<T&> struct P<T*> { static constexpr int v = 3; };

int main() {
  static_assert(kind<long long> == 1 && kind<char> == 0);
  static_assert(K<double>::v == 2 && K<short>::v == 0);
  static_assert(P<long long*>::v == 3 && P<char*>::v == 0 && P<long long>::v == 0);
  return kind<long long> + K<double>::v + P<long long*>::v == 6 ? 0 : 1;
}
