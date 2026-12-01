// [class.conv.fct]/9, [over.match.copy], [over.match.conv]: a base's non-explicit conversion
// functions initialize by copy-initialization and pass arguments. [class.member.lookup]: a
// derived class's conversion function hides a base's only when both convert to the same type.
// [over.match.funcs.general]/4: an inherited conversion function's implicit object parameter
// is ranked as the derived class's, so the exact second standard conversion decides.
struct B {
  int v;
  operator bool() const { return v != 0; }
  operator int() const { return v; }
};
struct I : B {};

struct H : B {
  operator int() const { return v + 100; }  // hides B::operator int only
};

struct L : B {
  operator long() const { return 7; }
};

int take(int n) { return n; }

int main() {
  I i{{5}};
  bool b = i;
  int n = i;
  if (!b || n != 5) return 1;
  if (take(i) != 5) return 2;
  if (static_cast<int>(i) != 5) return 3;
  H h{{1}};
  int m = h;
  bool hb = h;
  if (m != 101 || !hb) return 4;
  L l{{3}};
  int x = l;  // B::operator int: exact, against operator long's integral conversion
  long y = l;
  if (x != 3 || y != 7) return 5;
  return 0;
}
