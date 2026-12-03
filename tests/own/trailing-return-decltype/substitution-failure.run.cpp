// #1884 [temp.deduct.general]/8, example 9 of [temp.deduct.general]/10, [over.best.ics]/4
// An invalid trailing return type removes the template from the candidates. The remaining
// function is then viable through a converting constructor from another class.
struct X {};
struct Y {
  int made;
  Y(X) : made(1) {}
};

int g(int);
template <class T>
auto f(T t1, T t2) -> decltype(t1 + t2) { return 0; }  // X + X is invalid
int f(Y a, Y b) { return a.made + b.made + 10; }

template <class T>
auto h(T t) -> decltype(g(t)) { return 0; }  // g(X) is invalid
int h(Y y) { return y.made + 20; }

int main() {
  X x1, x2;
  if (f(x1, x2) != 12) return 1;
  if (f(3, 4) != 0) return 2;
  if (h(x1) != 21) return 3;
  if (h(5) != 0) return 4;
  return 0;
}
