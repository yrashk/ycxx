// [dcl.asm], GNU extended asm (#1890): an empty template with input operands and a memory
// clobber evaluates each operand once, in order, then orders memory like the operand-free form.
template <class = void>
void* wipe(void* s, int c, unsigned long n) noexcept {
  __builtin_memset(s, c, n);
  asm volatile("" : : "r"(s) : "memory");
  return s;
}

int order = 0;
int first = 0, second = 0;
int* mark(int& slot) {
  slot = ++order;
  return &slot;
}

int main() {
  char secret[8] = "secret";
  void* p = wipe(secret, 0, sizeof secret);
  bool wiped = p == secret && secret[0] == 0 && secret[5] == 0;

  asm("" : : "r"(mark(first)), "g"(mark(second)) : "memory");  // implicitly volatile
  bool ordered = first == 1 && second == 2 && order == 2;

  long value = 42;
  asm volatile("" :: "r"(value), "m"(value) : "memory");  // `::` separates outputs from inputs
  return wiped && ordered && value == 42 ? 0 : 1;
}
