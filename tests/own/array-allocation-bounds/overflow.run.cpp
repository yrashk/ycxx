// #649 [expr.new]/9, [replacement.functions]: a bound whose array would exceed SIZE_MAX bytes,
// or a negative one, must not wrap around to a small allocation. Clang and ycxx then ask the
// allocator for SIZE_MAX bytes, which the library's operator new[] cannot provide, so it throws
// std::bad_alloc; the draft asks for its derived std::bad_array_new_length without calling the
// allocator, which GCC throws (docs/compatibility.toml). This replacement records the request.
// XFAIL: gcc throws std::bad_array_new_length without calling the allocator ([expr.new]/9)
// STDOUT: 20 1 1 1 0
using size_t = decltype(sizeof 0);
extern "C" int printf(const char*, ...);

size_t requested;
long long pool[8];
void* operator new[](size_t n) {
  requested = n;
  return pool;
}
void operator delete[](void*) noexcept {}

int* make_ints(unsigned long n) { return new int[n]; }
char* make_chars(long n) { return new char[n]; }
size_t request(int* p) {
  delete[] p;
  return requested;
}

int main() {
  const size_t most = ~size_t{0};
  const size_t small = request(make_ints(5));
  const bool half = request(make_ints(most / 2)) == most;
  const bool quarter = request(make_ints(most / 4 + 1)) == most;
  make_chars(-1);
  const bool negative = requested == most;
  const bool largest = request(make_ints(most / 4)) == most;
  printf("%zu %d %d %d %d\n", small, half, quarter, negative, largest);
  return 0;
}
