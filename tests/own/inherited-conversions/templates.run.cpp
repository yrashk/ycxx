// [class.conv.fct]/9 with class templates: a class template specialization's conversion
// functions are inherited, by a class and by a class template whose base is dependent, and a
// base's conversion function template is a candidate too ([temp.deduct.conv]).
template <class T> struct Box {
  T v;
  explicit operator bool() const { return v != T(0); }
  operator T() const { return v; }
};
struct I : Box<int> {};

template <class T> struct Stream : Box<T> {};

struct Any {
  template <class T> operator T() const { return T(7); }
};
struct A : Any {};

int main() {
  I i{{3}};
  if (!i) return 1;
  int n = i;
  if (n != 3) return 2;
  Stream<long> s{{0}};
  if (s) return 3;
  if (!!s) return 4;
  long l = Stream<long>{{9}};
  if (l != 9) return 5;
  int x = A{};
  double y = A{};
  if (x != 7 || y != 7.0) return 6;
  return 0;
}
