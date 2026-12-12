// [over.ics.rank]/3.2.5: of two standard conversion sequences that differ only in their
// qualification conversion ([conv.qual]), the one yielding the less qualified of two similar
// types is better; [over.ics.rank]/3.2.1: a sequence without the qualification conversion is a
// proper subsequence of one with it. Pointer conversions to void ([conv.ptr]/2) and to a base
// class ([conv.ptr]/3) are followed by the qualification conversion. #1852
struct A {};
struct B : A {};
struct C : B {};

constexpr int v(void*) { return 1; }
constexpr int v(const void*) { return 2; }

constexpr int cv(const void*) { return 1; }
constexpr int cv(const volatile void*) { return 2; }

constexpr int p(const int*) { return 1; }
constexpr int p(const volatile int*) { return 2; }

constexpr int pp(const int* const*) { return 1; }
constexpr int pp(const volatile int* const volatile*) { return 2; }

constexpr int b(const B*) { return 1; }
constexpr int b(const volatile B*) { return 2; }

constexpr int nb(B*) { return 1; }
constexpr int nb(const B*) { return 2; }

constexpr int ident(int*) { return 1; }
constexpr int ident(const int*) { return 2; }

int i;
int arr[4];
int* ptr = &i;
C c;

static_assert(v(&i) == 1);
static_assert(v(arr) == 1);
static_assert(cv(&i) == 1);
static_assert(cv(arr) == 1);
static_assert(p(&i) == 1);
static_assert(pp(&ptr) == 1);
static_assert(b(&c) == 1);
static_assert(nb(&c) == 1);
static_assert(ident(&i) == 1);
static_assert(ident(arr) == 1);

// libycxx's std::bsearch pair has this shape.
constexpr int search(void*, const void*) { return 1; }
constexpr int search(const void*, const void*) { return 2; }
static_assert(search(arr, &i) == 1);

int main() {
  int local[2] = {};
  const int* constant = local;
  if (v(local) != 1) return 1;
  if (v(constant) != 2) return 2;
  if (cv(constant) != 1) return 3;
  if (p(constant) != 1) return 4;
  if (b(&c) != 1) return 5;
  return 0;
}
