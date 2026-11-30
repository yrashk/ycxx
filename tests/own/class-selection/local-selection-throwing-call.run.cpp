// #1879 [expr.cond]/7.1, [dcl.init.general]/16.6.1, [class.temporary]/4, [except.terminate]
// A selected class initializer that calls a potentially throwing function in a frame without
// unwind cleanups: an exception would terminate there, so no exceptional cleanup is needed.
// locale_num.hpp's num_put: `const string g = c ? np.grouping() : string();`.
int destroyed;

struct Text {
  int length;
  explicit Text(int n) noexcept : length(n) {}
  Text() noexcept : length(0) {}
  Text(const Text& other) noexcept : length(other.length) {}
  ~Text() { ++destroyed; }
};

struct Punct {
  int size;
  Text grouping() const { return Text(size); }  // potentially throwing
};

Text make(int n);
Text make(int n) { return Text(n); }

template <class C>
int grouped(const Punct& p, C begin, C end) {
  const Text grouping = end > begin ? p.grouping() : Text();
  return grouping.length;
}

int plain(bool b, int n) {
  Text t = b ? make(n) : Text(n + 1);
  return t.length;
}

int main() {
  if (grouped(Punct{3}, 1, 2) != 3 || destroyed != 1) return 1;
  if (grouped(Punct{3}, 2, 1) != 0 || destroyed != 2) return 2;
  if (plain(true, 7) != 7 || destroyed != 3) return 3;
  if (plain(false, 7) != 8 || destroyed != 4) return 4;
  return 0;
}
