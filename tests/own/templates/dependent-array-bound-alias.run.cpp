// #1191 [dcl.array]/1, [temp.dep.constexpr]/2-3, [temp.alias]/2
// An alias template's array bound may be any value-dependent constant expression, not only a
// non-type parameter: a layout query, arithmetic on one, a member constant. Each specialization
// of the alias has the bound its arguments give, in a namespace alias template, a member alias
// template of a class template and an ordinary member alias.
template <class, class> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;

template <class A> using bytes = char[sizeof(A)];
static_assert(same<bytes<int>, char[sizeof(int)]>);
static_assert(same<bytes<double>, char[sizeof(double)]>);

template <class T> using row = T[sizeof(T) + 1];
static_assert(same<row<char>, char[2]>);
static_assert(same<row<short>, short[sizeof(short) + 1]>);

template <int M> using shifted = int[M * 2 - 1];
static_assert(same<shifted<3>, int[5]>);

template <class A> struct Y {
  template <class U> using array = U[sizeof(A)];
  using buffer = unsigned char[sizeof(A) / 2];
  static constexpr int n = sizeof(A) * 3;
  using tripled = A[n];
};
static_assert(same<Y<int>::array<short>, short[sizeof(int)]>);
static_assert(same<Y<long>::buffer, unsigned char[sizeof(long) / 2]>);
static_assert(same<Y<short>::tripled, short[sizeof(short) * 3]>);

template <class T> int extent(row<T>& r) { return sizeof(r) / sizeof(T); }

int main() {
  bytes<int> b{};
  if (sizeof(b) != sizeof(int)) return 1;
  row<char> r{};
  r[1] = 7;
  if (extent<char>(r) != 2 || r[1] != 7) return 2;
  Y<int>::array<short> a{};
  return sizeof(a) == sizeof(int) * sizeof(short) ? 0 : 3;
}
