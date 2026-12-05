// [dcl.init.list]/3.10: a reference initialized from a braced list other than one element binds
// a temporary of its referenced type list-initialized from the list, so `{}` value-initializes it.
// A call argument used to read a missing object (#329).
int sole(const int& r) { return r; }
int overloaded(const int& r) { return r; }
int overloaded(long, long) { return -1; }
double from_list(const double& d) { return d; }

int main() {
  const int& zero = {};
  if (zero != 0) return 1;
  const int& braced{};
  if (braced != 0) return 2;
  int&& moved = {};
  if (moved != 0) return 3;
  const int (&pair)[2] = {4, 5};
  if (pair[0] + pair[1] != 9) return 4;
  if (sole({}) != 0 || sole({6}) != 6) return 5;
  if (overloaded({}) != 0 || overloaded({7}) != 7) return 6;
  if (from_list({}) != 0.0) return 7;
  return 0;
}
