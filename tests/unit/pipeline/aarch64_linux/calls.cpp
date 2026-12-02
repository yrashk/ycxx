// Calls, recursion, function pointers, globals and string data in one freestanding program.
static int depth = 0;

int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
long twice(long x) { return 2 * x; }
long apply(long (*f)(long), long x) { return f(x); }
int count_down(int n) {
  ++depth;
  return n == 0 ? depth : count_down(n - 1);
}

unsigned length(const char* s) {
  unsigned n = 0;
  while (s[n]) ++n;
  return n;
}

const char* const words[] = {"zero", "one", "two", "three"};
char buffer[16];
int counter;

int main() {
  if (fib(10) != 55) return 1;
  if (apply(twice, 21) != 42) return 2;
  if (count_down(5) != 6) return 3;
  if (length(words[3]) != 5 || words[1][0] != 'o') return 4;
  for (int i = 0; i < 15; ++i) buffer[i] = static_cast<char>('a' + i);
  if (length(buffer) != 15 || buffer[14] != 'o') return 5;
  for (int i = 0; i < 1000; ++i) ++counter;
  if (counter != 1000) return 6;
  char c = static_cast<char>(200);  // unsigned on AArch64 Linux
  if (c < 0) return 7;
  return 0;
}
