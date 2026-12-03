// Variadic definitions read AAPCS64's va_list: general and floating register arguments, then
// the stack, and a va_list passed on and copied.
int sum(int n, ...) {
  __builtin_va_list ap;
  __builtin_va_start(ap, n);
  int total = 0;
  for (int i = 0; i < n; ++i) total += __builtin_va_arg(ap, int);
  __builtin_va_end(ap);
  return total;
}

double mixed(int n, ...) {
  __builtin_va_list ap;
  __builtin_va_start(ap, n);
  double total = 0;
  for (int i = 0; i < n; ++i) total += i % 2 ? __builtin_va_arg(ap, double) : __builtin_va_arg(ap, long);
  __builtin_va_end(ap);
  return total;
}

long sum_list(int n, __builtin_va_list ap) {
  long total = 0;
  for (int i = 0; i < n; ++i) total += __builtin_va_arg(ap, long);
  return total;
}

long forward(int n, ...) {
  __builtin_va_list ap, copy;
  __builtin_va_start(ap, n);
  __builtin_va_copy(copy, ap);
  long first = sum_list(n, ap);
  long second = sum_list(n, copy);
  __builtin_va_end(copy);
  __builtin_va_end(ap);
  return first == second ? first : -1;
}

// Named arguments that fill the registers leave the variable ones to the stack.
long after_registers(long a, long b, long c, long d, long e, long f, long g, long h, long i, ...) {
  __builtin_va_list ap;
  __builtin_va_start(ap, i);
  long total = a + b + c + d + e + f + g + h + i;
  total += __builtin_va_arg(ap, long);
  total += static_cast<long>(__builtin_va_arg(ap, double));
  __builtin_va_end(ap);
  return total;
}

int main() {
  if (sum(3, 1, 2, 3) != 6) return 1;
  if (sum(12, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12) != 78) return 2;
  if (mixed(4, 1L, 2.5, 3L, 4.5) != 11.0) return 3;
  if (mixed(20, 1L, 1.0, 1L, 1.0, 1L, 1.0, 1L, 1.0, 1L, 1.0, 1L, 1.0, 1L, 1.0, 1L, 1.0, 1L, 1.0, 1L, 1.0) != 20.0)
    return 4;
  if (forward(10, 1L, 2L, 3L, 4L, 5L, 6L, 7L, 8L, 9L, 10L) != 55) return 5;
  if (after_registers(1, 2, 3, 4, 5, 6, 7, 8, 9, 10L, 11.0) != 66) return 6;
  return 0;
}
