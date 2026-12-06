// CHECKS: l-size sum-55 l-head-value l-head-next-next-value pool-0-value-null pool-4-next sum-39
#include "../coverage-checks.h"
// δ s1 (#86): a singly linked list in a global array of nodes: arrays of structs, a struct
// with a pointer to its own type, `->` chains, a forward-declared struct used through a pointer
// before its definition ([class.mem], [basic.types.general], [expr.ref]).
// EXIT: 0
struct Node;

struct List {
  Node* head;
  int size;
};

struct Node {
  int value;
  Node* next;
};

Node pool[8];
int used = 0;

void push_front(List* l, int v) {
  Node* n = &pool[used];
  used++;
  n->value = v;
  n->next = l->head;
  l->head = n;
  l->size++;
}

int sum(List* l) {
  int s = 0;
  for (Node* n = l->head; n != nullptr; n = n->next) s += n->value;
  return s;
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  List l;
  l.head = nullptr;
  l.size = 0;
  for (int i = 1; i <= 5; i++) push_front(&l, i * i);
  checks.fail_if("l-size", (l.size != 5) ? true : false);
  checks.fail_if("sum-55", (sum(&l) != 55) ? true : false);
  checks.fail_if("l-head-value", (l.head->value != 25) ? true : false);
  checks.fail_if("l-head-next-next-value", (l.head->next->next->value != 9) ? true : false);
  checks.fail_if("pool-0-value-null", (pool[0].value != 1 || pool[0].next != nullptr) ? true : false);
  if (checks.fail_if("pool-4-next", (pool[4].next != &pool[3]) ? true : false))
    return 6;
  // unlink the second node
  l.head->next = l.head->next->next;
  l.size--;
  checks.fail_if("sum-39", (sum(&l) != 39) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
