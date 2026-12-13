// XFAIL: clang Clang rejects a bool-backed enumeration operand for GNU atomics.
enum class Flag : bool { off, on };

int main() {
  Flag flag = Flag::off;
  __atomic_store_n(&flag, Flag::on, __ATOMIC_RELEASE);
  if (__atomic_exchange_n(&flag, Flag::off, __ATOMIC_ACQ_REL) != Flag::on) return 1;
  Flag expected = Flag::on;
  if (__atomic_compare_exchange_n(&flag, &expected, Flag::on, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return 2;
  if (expected != Flag::off) return 3;
  if (!__atomic_compare_exchange_n(&flag, &expected, Flag::on, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return 4;
  return __atomic_load_n(&flag, __ATOMIC_ACQUIRE) == Flag::on ? 0 : 5;
}
