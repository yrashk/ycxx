// [except.ctor]/3, [class.base.init]/9: members with nontrivial destructors initialized by their
// defaults, and an exception from a later default destroys the earlier members (#118).
#include <string>
#include <vector>

int destroyed = 0;
struct Counted {
  int id;
  Counted(int i) : id(i) {}
  ~Counted() { ++destroyed; }
};
struct Boom {
  Boom(int) { throw 7; }
};

struct Strings { std::string text = "abc"; std::vector<int> values{1, 2, 3}; };
struct Unwinds { Counted first{1}; Boom second{2}; };

int main() {
  {
    Strings strings;
    if (strings.text.size() != 3 || strings.values.size() != 3 || strings.values[2] != 3) return 1;
  }
  try {
    Unwinds u;
    return 2;
  } catch (int e) {
    if (e != 7) return 3;
  }
  if (destroyed != 1) return 4;
  return 0;
}
