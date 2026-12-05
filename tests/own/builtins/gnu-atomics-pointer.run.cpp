// #2630 GNU __atomic builtins on pointer objects: load, store, exchange and compare-exchange of
// object and function pointers, and address arithmetic that counts bytes, not elements, as GCC
// and Clang do (docs/EXTENSIONS.md). Single-threaded. The list push is libycxx's `tzdb_list`.
// EXIT: 0
struct Node {
  Node* next;
  int value;
};

struct List {
  Node* head = nullptr;
  void push_front(Node* n) noexcept {
    n->next = __atomic_load_n(&head, __ATOMIC_RELAXED);
    __atomic_store_n(&head, n, __ATOMIC_RELEASE);
  }
  const Node* front() const noexcept { return __atomic_load_n(&head, __ATOMIC_ACQUIRE); }
};

int answer() { return 42; }
int other() { return 7; }

int elements[8];

int main() {
  Node a{nullptr, 1}, b{nullptr, 2};
  List list;
  list.push_front(&a);
  list.push_front(&b);
  if (list.front() != &b || list.front()->next != &a || a.next != nullptr) return 1;

  // Arithmetic in bytes; the *_fetch forms return the new value.
  int* p = elements;
  if (__atomic_fetch_add(&p, sizeof(int), __ATOMIC_SEQ_CST) != elements || p != elements + 1) return 2;
  if (__atomic_add_fetch(&p, 2 * sizeof(int), __ATOMIC_RELAXED) != elements + 3) return 3;
  if (__atomic_fetch_sub(&p, 3 * sizeof(int), __ATOMIC_ACQ_REL) != elements + 3 || p != elements) return 4;
  if (__atomic_sub_fetch(&p, -3 * long(sizeof(int)), __ATOMIC_RELAXED) != elements + 3) return 5;
  char text[4] = {};
  void* bytes = text;
  __atomic_fetch_add(&bytes, 1, __ATOMIC_RELAXED);
  if (bytes != static_cast<void*>(text + 1)) return 6;

  // Exchange and compare-exchange; a failed compare-exchange updates the expected pointer.
  Node* q = nullptr;
  Node* expected = nullptr;
  if (!__atomic_compare_exchange_n(&q, &expected, &a, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE) || q != &a)
    return 7;
  if (__atomic_exchange_n(&q, &b, __ATOMIC_RELAXED) != &a || q != &b) return 8;
  if (__atomic_compare_exchange_n(&q, &expected, nullptr, true, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST) ||
      expected != &b || q != &b)
    return 9;

  // Function pointers.
  int (*f)() = answer;
  int (*was)() = __atomic_exchange_n(&f, &other, __ATOMIC_SEQ_CST);
  return was() == 42 && __atomic_load_n(&f, __ATOMIC_RELAXED)() == 7 ? 0 : 10;
}
