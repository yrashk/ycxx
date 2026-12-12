// [over.ics.rank]/4.4, /4.5: with B derived from A and C from B, converting C* to B* is better
// than to A*, and converting B* to A* is better than to void*, a following qualification
// conversion included. #1852
struct A {};
struct B : A {};
struct C : B {};

constexpr int near(A*) { return 1; }
constexpr int near(B*) { return 2; }

constexpr int base(A*) { return 1; }
constexpr int base(void*) { return 2; }

constexpr int qualified(const A*) { return 1; }
constexpr int qualified(const void*) { return 2; }

constexpr int mixed(const A*) { return 1; }
constexpr int mixed(void*) { return 2; }

C c;
B b;
const C cc{};

static_assert(near(&c) == 2);
static_assert(base(&b) == 1);
static_assert(base(&c) == 1);
static_assert(qualified(&c) == 1);
static_assert(qualified(&cc) == 1);
static_assert(mixed(&c) == 1);

int main() {
  C local;
  if (near(&local) != 2) return 1;
  if (base(&local) != 1) return 2;
  return 0;
}
