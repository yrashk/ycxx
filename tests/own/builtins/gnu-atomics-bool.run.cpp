struct Flags {
  unsigned char before = 0x5a;
  bool ready = false;
  unsigned char after = 0xa5;
};

int main() {
  Flags flags;
  if (__atomic_load_n(&flags.ready, __ATOMIC_ACQUIRE)) return 1;
  __atomic_store_n(&flags.ready, true, __ATOMIC_RELEASE);
  if (!__atomic_exchange_n(&flags.ready, false, __ATOMIC_ACQ_REL)) return 2;
  bool expected = true;
  if (__atomic_compare_exchange_n(&flags.ready, &expected, true, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return 3;
  if (expected) return 4;
  if (!__atomic_compare_exchange_n(&flags.ready, &expected, true, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return 5;
  if (!__atomic_load_n(&flags.ready, __ATOMIC_ACQUIRE) || expected) return 6;
  return flags.before == 0x5a && flags.after == 0xa5 ? 0 : 7;
}
