// The other side of pack-index-values.run.cpp, compiled by Clang: declarations only.
template <int... Vs> struct X { static constexpr int v = (Vs + ... + 0); };
template <int I, int... Vs> X<Vs...[I]> at(X<Vs...>);
template <int... Vs> X<Vs...[sizeof...(Vs) - 1]> tail(X<Vs...>);

int peer() {
  if (at<1>(X<4, 5, 6>{}).v != 5) return 11;
  if (tail(X<1, 2, 3>{}).v != 3) return 12;
  return 0;
}
