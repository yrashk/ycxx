// [temp.inst]/3, [class.mem.general]: a specialization's default member initializer of class
// type is instantiated where an initialization uses it (#118).
struct KV { int key; int value; };
struct Sum {
  int total = 0;
  Sum(int a, int b) : total(a + b) {}
};

template <class T> struct Valued { T slot{1, 2}; };
template <class T> struct Empty { T slot{}; };
template <class T> struct Made { T slot = T(3, 4); };
template <class T> struct Pair {
  T first{};
  KV second{5, 6};
};

int main() {
  Valued<KV> valued;
  if (valued.slot.key != 1 || valued.slot.value != 2) return 1;
  Valued<Sum> summed;
  if (summed.slot.total != 3) return 2;
  Empty<KV> empty;
  if (empty.slot.key != 0 || empty.slot.value != 0) return 3;
  Empty<int> scalar;  // a scalar default keeps its constant value
  if (scalar.slot != 0) return 4;
  Made<Sum> made;
  if (made.slot.total != 7) return 5;
  Pair<int> pair{1};
  if (pair.first != 1 || pair.second.key != 5 || pair.second.value != 6) return 6;
  Pair<KV> nested;
  if (nested.first.key != 0 || nested.second.value != 6) return 7;
  Valued<KV> listed{};
  if (listed.slot.value != 2) return 8;
  return 0;
}
