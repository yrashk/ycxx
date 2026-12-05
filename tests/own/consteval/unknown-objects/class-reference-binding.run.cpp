// #2140, #367: a namespace-scope reference to a class object that is not usable in constant
// expressions has a constant initializer: the object's address, which naming the object of
// unknown value gives without reading it ([expr.const], [basic.start.static]).
// EXIT: 0
template <class T> struct Box { T v; };
Box<int> i{1};
Box<int>& ok = i;
struct P { int a; int b; };
P p{3, 4};
const P& cp = p;
int* pb = &p.b;
int main() {
  ok.v = 7;
  if (i.v != 7) return 1;
  if (&cp != &p || cp.b != 4) return 2;
  *pb = 9;
  if (p.b != 9) return 3;
  return 0;
}
