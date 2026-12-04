// The oracle's side of dependent-array-bound-symbols.run.cpp: the declarations alone, so these
// calls name the test's specializations.
template <int M> int pick(int (&)[M + 1]);
template <int M> int pick(int (&)[M * 2]);
template <class T> int own_size(T (&)[sizeof(T)]);
template <class T> int halves(const T (&)[sizeof(T) / 2]);
template <class T> using row = T[sizeof(T) + 1];
template <class T> int extent(row<T>&);
template <int M> using arr = int[M + 1];
template <int M> int plus(arr<M>&);

int peer() {
  int five[5]{}, six[6]{}, two[2]{};
  char one[1]{};
  const long ls[sizeof(long) / 2]{};
  row<char> r{};
  return pick<4>(five) + pick<3>(six) + own_size(one) + halves(ls) + extent<char>(r) + plus<1>(two);
}
