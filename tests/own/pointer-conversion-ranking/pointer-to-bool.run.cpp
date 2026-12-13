// [over.ics.rank]/4.1: of two conversions of the same rank, one that does not convert a pointer
// or a pointer to member to bool is better than one that does ([conv.bool], [conv.ptr]). #1852
struct S { int m; };

constexpr int f(bool) { return 1; }
constexpr int f(const void*) { return 2; }

constexpr int g(bool) { return 1; }
constexpr int g(void*) { return 2; }

constexpr int h(bool) { return 1; }
constexpr int h(int) { return 2; }

// [over.ics.rank]/3.3: through one conversion function, its second standard conversions.
struct Handle {
  int* p;
  constexpr operator int*() const { return p; }
};

int i;
int arr[4];
const char* text = "x";

static_assert(f(&i) == 2);
static_assert(f(arr) == 2);
static_assert(f("x") == 2);
static_assert(g(&i) == 2);
static_assert(h(true) == 1);  // an exact match, not the tie-break
static_assert(h(&i) == 1);    // the only viable candidate
static_assert(f(Handle{&i}) == 2);

int main() {
  int local = 0;
  if (f(text) != 2) return 1;
  if (f(&local) != 2) return 2;
  if (g(arr) != 2) return 3;
  return 0;
}
