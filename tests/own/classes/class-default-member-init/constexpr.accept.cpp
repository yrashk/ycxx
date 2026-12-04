// [class.default.ctor]/4, [dcl.constexpr]: the implicit default constructor of a class with a
// default member initializer of class type is constexpr, and it is potentially throwing only if
// an initializer is ([except.spec]/8) (#118).
struct KV { int key; int value; };
struct Sum {
  int total = 0;
  constexpr Sum(int a, int b) : total(a + b) {}
};
struct Throwing {
  int total = 0;
  Throwing(int a) : total(a) {}
};

struct Braced { KV slot{1, 2}; };
struct Constructed { Sum sum{4, 5}; int extra = 1; };
struct Runtime { Throwing value{3}; };
template <class T> struct Valued { T slot{6, 7}; };

constexpr int defaulted() {
  Braced braced;
  Constructed constructed;
  Valued<KV> valued;
  return braced.slot.value + constructed.sum.total + valued.slot.key;
}
static_assert(defaulted() == 2 + 9 + 6);

constexpr Braced listed{};
static_assert(listed.slot.key == 1 && listed.slot.value == 2);
constexpr Constructed value = Constructed();
static_assert(value.sum.total == 9 && value.extra == 1);

static_assert(noexcept(Braced()));
static_assert(!noexcept(Constructed()));  // Sum(int, int) is potentially throwing
static_assert(!noexcept(Runtime()));

int main() { return defaulted() - 17; }
