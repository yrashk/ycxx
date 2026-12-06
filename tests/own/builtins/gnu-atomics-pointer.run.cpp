// GNU __atomic_load_n / __atomic_store_n / __atomic_exchange_n / __atomic_compare_exchange_n
// on naturally aligned pointer types (used by libycxx's chrono tzdb_list).
struct Node {
  int value;
  Node* next;
};

int main() {
  Node a{10, nullptr};
  Node b{20, &a};
  Node* head = nullptr;

  if (__atomic_load_n(&head, __ATOMIC_ACQUIRE) != nullptr) return 1;
  __atomic_store_n(&head, &a, __ATOMIC_RELEASE);
  Node* loaded = __atomic_load_n(&head, __ATOMIC_ACQUIRE);
  if (loaded != &a || loaded->value != 10) return 2;

  Node* prev = __atomic_exchange_n(&head, &b, __ATOMIC_ACQ_REL);
  if (prev != &a || head != &b) return 3;

  Node* expected = &a;
  if (__atomic_compare_exchange_n(&head, &expected, nullptr, false, __ATOMIC_SEQ_CST, __ATOMIC_ACQUIRE))
    return 4;
  if (expected != &b) return 5;

  if (!__atomic_compare_exchange_n(&head, &expected, &a, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
    return 6;
  if (__atomic_load_n(&head, __ATOMIC_SEQ_CST) != &a) return 7;

  // Const-qualified pointer to pointer load.
  Node* const* cptr = &head;
  if (__atomic_load_n(cptr, __ATOMIC_ACQUIRE) != &a) return 8;

  return 0;
}
