// [over.ics.list]/7, [over.match.list]/1.1, [over.best.ics]: a braced argument converts to a class
// with an initializer-list constructor that takes the list by a user-defined conversion sequence,
// before any other constructor or the class's constructor templates are considered (#231).
#include <initializer_list>
#include <vector>

struct Two {
  Two(int, int) {}
};
struct Counted {
  int n = 0;
  Counted(std::initializer_list<int> values) : n(int(values.size())) {}
};

int pick(std::vector<int> v) { return int(v.size()); }
int pick(Two) { return -1; }

int count(Counted c) { return c.n; }
int count(Two) { return -1; }

int bound(const Counted& c) { return c.n; }
int bound(Two) { return -1; }

int lvalue(Counted&) { return -1; }
int lvalue(Two) { return 2; }

struct Word {
  int length = 0;
  Word(const char* s) { while (s[length]) ++length; }
};
struct Words {
  int total = 0;
  Words(std::initializer_list<Word> words) {
    for (const Word& w : words) total += w.length;
  }
};
int strings(Words w) { return w.total; }
int strings(Two) { return -1; }

int standard(Counted) { return -1; }
int standard(long) { return 1; }

int main() {
  if (pick({1, 2, 3}) != 3) return 1;  // Two(int, int) does not take three
  if (count({4, 5, 6, 7}) != 4) return 2;
  if (count({}) != 0) return 3;        // Counted has no default constructor: an empty list
  if (bound({1, 2, 3}) != 3) return 4;
  if (lvalue({1, 2}) != 2) return 5;   // the temporary cannot bind Counted&
  if (standard({1}) != 1) return 6;    // a standard conversion beats a user-defined one
  if (strings({"a", "bcd"}) != 4) return 7;  // [over.ics.list]/5: user-defined element conversions
  return 0;
}
