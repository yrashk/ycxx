// [class.base.init]/9, [class.dtor]: members with nontrivial destructors initialized by their
// defaults, destroyed with the object (#118).
#include <string>
#include <vector>

int destroyed = 0;
struct Counted {
  int id;
  Counted(int i) : id(i) {}
  ~Counted() { ++destroyed; }
};

struct Strings { std::string text = "abc"; std::vector<int> values{1, 2, 3}; };
struct Owners { Counted first{1}; Counted second = Counted(2); };

int main() {
  {
    Strings strings;
    if (strings.text.size() != 3 || strings.values.size() != 3 || strings.values[2] != 3) return 1;
  }
  {
    Owners owners;
    if (owners.first.id != 1 || owners.second.id != 2) return 2;
  }
  if (destroyed != 2) return 3;
  Owners* heap = new Owners;
  delete heap;
  if (destroyed != 4) return 4;
  return 0;
}
