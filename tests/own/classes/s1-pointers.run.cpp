// CHECKS: c-hits-2 c-misses-5 p-hits c-misses-15 c-hits-1 c-hits p-value
#include "../coverage-checks.h"
// δ s1 (#86): pointers to structs, `->`, the address of a member (`&s.x`), and `(*p).m`
// ([expr.ref], [expr.unary.op]).
// EXIT: 0
struct Counter {
  int hits;
  int misses;
};

void hit(Counter* c) { c->hits = c->hits + 1; }
void bump(int* p) { *p += 10; }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  Counter c;
  c.hits = 0;
  c.misses = 0;
  Counter* p = &c;
  hit(p);
  hit(&c);
  checks.fail_if("c-hits-2", (c.hits != 2) ? true : false);
  p->misses = 5;
  checks.fail_if("c-misses-5", (c.misses != 5) ? true : false);
  (*p).hits = 9;
  checks.fail_if("p-hits", (p->hits != 9) ? true : false);
  bump(&c.misses);
  checks.fail_if("c-misses-15", (c.misses != 15) ? true : false);
  int* m = &p->hits;
  *m = 1;
  checks.fail_if("c-hits-1", (c.hits != 1) ? true : false);
  checks.fail_if("c-hits", (&c.hits != &p->hits) ? true : false);
  checks.fail_if("p-value", (&(*p) != &c) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
