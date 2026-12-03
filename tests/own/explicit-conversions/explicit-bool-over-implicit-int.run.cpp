// [over.match.conv]/1.1, [over.match.best.general]/2.2, [over.ics.rank]/3.2.2: in a contextual
// conversion the explicit conversion to bool (an identity) beats the implicit conversion to int
// (a boolean conversion); copy-initialization of an int sees only the implicit one.
struct Both {
  int v;
  explicit operator bool() const { return v == 1; }
  operator int() const { return v + 40; }
};

int main(int argc, char**) {
  Both b{argc};
  if (!b) return 1;      // operator bool: true; operator int would give 41, also true
  Both z{argc + 1};
  if (z) return 2;       // operator bool: false; operator int would give 42, true
  int i = b;             // operator int
  return i == argc + 40 ? 0 : 3;
}
