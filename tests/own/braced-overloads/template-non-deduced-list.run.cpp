// [temp.deduct.call]/1: a braced list argument whose parameter is not an initializer_list or an
// array makes that parameter a non-deduced context. The other arguments, explicit template
// arguments and defaults give the specialization, and the list converts to its parameter
// ([over.ics.list]). A template whose parameter the list leaves undeduced is not viable (#329).
// EXIT: 0
struct Point {
  int x = 0, y = 0;
};

template <class T>
int take(const T& t) {
  return sizeof(t) == sizeof(T) ? 1 : 100;
}

template <class T>
concept Implicit = requires { take<T>({}); };
struct NoDefault {
  explicit NoDefault(int) {}
};
static_assert(Implicit<int>);
static_assert(Implicit<Point>);
static_assert(!Implicit<NoDefault>);

template <class T>
int pick(T, const T&) {
  return 2;
}

template <class T = long>
int defaulted(T) {
  return sizeof(T) == sizeof(long) ? 3 : 100;
}

template <class T>
int undeduced(T) {
  return 100;
}
int undeduced(Point p) {
  return p.x + p.y;
}

template <class T>
int sum(T a, const Point& p) {
  return a + p.x + p.y;
}

int main() {
  if (take<int>({}) != 1) return 1;
  if (take<Point>({1, 2}) != 1) return 2;
  if (pick(1, {}) != 2) return 3;
  if (defaulted({}) != 3) return 4;
  if (undeduced({1, 3}) != 4) return 5;  // only the non-template is viable
  if (sum(1, {2, 3}) != 6) return 6;
  return 0;
}
