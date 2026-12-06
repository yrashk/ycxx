// CHECKS: s-empty s-full s-peek s-pop s-top p-peek drain s-empty-2
#include "../coverage-checks.h"
// δ s2 (#86): a fixed-capacity stack: member functions defined in the class, implicit member
// access, calls with `.` and `->`, a member function calling another one
// ([class.mfct], [class.mfct.non.static], [expr.ref]).
// EXIT: 0
struct Stack {
  int items[8];
  int top;

  void clear() { top = 0; }
  bool empty() { return top == 0; }
  bool full() { return top == 8; }
  bool push(int v) {
    if (full()) return false;
    items[top++] = v;
    return true;
  }
  int pop() { return items[--top]; }
  int peek() { return items[top - 1]; }
};

int drain(Stack* s) {
  int total = 0;
  while (!s->empty()) total += s->pop();
  return total;
}

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  Stack s;
  s.clear();
  checks.fail_if("s-empty", (!s.empty()) ? true : false);
  for (int i = 1; i <= 10; i++) s.push(i);
  checks.fail_if("s-full", (!s.full()) ? true : false);
  checks.fail_if("s-peek", (s.peek() != 8) ? true : false);
  checks.fail_if("s-pop", (s.pop() != 8) ? true : false);
  checks.fail_if("s-top", (s.top != 7) ? true : false);
  Stack* p = &s;
  p->push(100);
  checks.fail_if("p-peek", (p->peek() != 100) ? true : false);
  checks.fail_if("drain", (drain(&s) != 128) ? true : false);
  checks.fail_if("s-empty-2", (!s.empty()) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
