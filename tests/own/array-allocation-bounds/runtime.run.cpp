// STDOUT-CHECKS: initializer-output zero-and-value-initialization explicit-initializers
// #649 [expr.new]/9, [expr.delete], [dcl.init.general]/9: scalar arrays whose bound is evaluated
// at run time, from bounds of several integer types, a constant that is not written literal
// arithmetic, a zero bound, and a template's dependent bound. Default-initialization leaves the
// elements alone; value-initialization zeroes them.
// STDOUT: hello array
// STDOUT: 0 0 6
// STDOUT: 21 1 3
extern "C" int printf(const char*, ...);

static char* clone(const char* s, unsigned long n) {
  unsigned long len = 0;
  while (len != n && s[len] != '\0') ++len;
  char* p = new char[len + 1];
  for (unsigned long i = 0; i != len; ++i) p[i] = s[i];
  p[len] = '\0';
  return p;
}

template <class T, unsigned long N>
struct SmallBuffer {
  T local[N];
  T* p;
  explicit SmallBuffer(unsigned long n) : p(n <= N ? local : new T[n]) {}
  ~SmallBuffer() {
    if (p != local) delete[] p;
  }
};

constexpr int six = 6;

int main(int argc, char**) {
  char* c = clone("hello array", 100);
  printf("%s\n", c);
  delete[] c;

  short count = short(argc + 2);
  int* zeros = new int[count]();
  long* longs = new long[six]();
  int zero_sum = 0;
  long long_sum = 0;
  for (int i = 0; i < count; ++i) zero_sum += zeros[i];
  for (int i = 0; i < six; ++i) long_sum += longs[i] + 1;
  delete[] zeros;
  delete[] longs;
  int* empty = new int[argc - 1];
  delete[] empty;
  printf("%d %ld %ld\n", zero_sum, long_sum - six, long_sum);

  SmallBuffer<wchar_t, 4> small(3);
  SmallBuffer<unsigned short, 4> large(static_cast<unsigned>(argc) * 20);
  for (unsigned i = 0; i < 20; ++i) large.p[i] = static_cast<unsigned short>(i + 1);
  int** pointers = new int*[argc + 1]();
  printf("%d %d %d\n", large.p[19] + large.p[0], small.p == small.local, int(pointers[argc] == nullptr) + 2);
  delete[] pointers;
  return 0;
}
