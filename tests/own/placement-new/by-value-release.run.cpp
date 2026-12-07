// [expr.new]/32: a placement deallocator receives the allocation's argument values.
// XFAIL: ycxx@darwin-arm64 ycxx's own Mach-O link does not take handler LSDAs yet (#72).
using Size = decltype(sizeof(0));

int copies;
int destroyed;
int released;
int cleanup_value;
bool same_argument;
bool fail_allocation;

struct Tag {
  int value;
  explicit Tag(int n) : value(n) {}
  Tag(const Tag& other) : value(other.value + 100) { ++copies; }
  ~Tag() { ++destroyed; }
};

Tag* allocation_argument;

void* operator new(Size n, Tag arg) {
  if (fail_allocation) throw 17;
  allocation_argument = &arg;
  arg.value += 2;
  return ::operator new(n);
}

void operator delete(void* storage, Tag arg) {
  ++released;
  same_argument = allocation_argument == &arg;
  cleanup_value = arg.value;
  ::operator delete(storage);
}

struct Registers { long first, second; };
int register_release;

void* operator new(Size n, int, Registers, const int&) { return ::operator new(n); }

void operator delete(void* storage, int prefix, Registers arg, const int& suffix) {
  if (prefix == 3 && arg.first == 12 && arg.second == 21 && suffix == 4) ++register_release;
  ::operator delete(storage);
}

int throw_during_initialization() { throw 13; }

int main() {
  try { (void) new (Tag(7)) int(throw_during_initialization()); }
  catch (int code) { if (code != 13) return 1; }
  if (!same_argument || cleanup_value != 9 || copies != 0 || released != 1 || destroyed != 1) return 2;

  fail_allocation = true;
  try { (void) new (Tag(8)) int(throw_during_initialization()); }
  catch (int code) { if (code != 17) return 3; }
  if (copies != 0 || released != 1 || destroyed != 2) return 4;

  const int suffix = 4;
  try { (void) new (3, Registers{12, 21}, suffix) int(throw_during_initialization()); }
  catch (int code) { if (code != 13) return 5; }
  return register_release == 1 ? 0 : 6;
}
