// CHECKS: p-v destroyed-3 q-v a-a m-a k-x destroyed-7 released destroyed-7-2 constructed
#include "../coverage-checks.h"
// [expr.new], [expr.delete]: single objects of class type through the usual global allocation
// and sized deallocation functions, with each form of initialization ([dcl.init.general]).
// PEER: class-allocation-provider.cpp
using Size = decltype(sizeof(0));
int allocation_count() noexcept;
Size allocation_size(int) noexcept;
void* allocation_address(int) noexcept;
int release_count() noexcept;
Size release_size(int) noexcept;
void* release_address(int) noexcept;
int unsized_releases() noexcept;

static int constructed, destroyed;

struct S {
  int v;
  S(int x) : v(x) { ++constructed; }
  ~S() { destroyed += v; }
};
struct Pair {
  int x, y;
  Pair() : x(1), y(2) {}
  Pair(int a, int b) : x(a), y(b) {}
};
struct Aggregate {
  int a;
  long b;
};
struct Defaults {
  int a = 7;
  int b;
};
struct Holder {
  Pair p;  // a class member: the implicit default constructor is not trivial
  int n;
};

// Each allocation is checked against the next one the provider recorded, in order.
static int next;
static bool allocated(const void* object, Size size) {
  int i = next++;
  return allocation_count() >= next && allocation_size(i) == size && allocation_address(i) == object;
}
static bool released(int count, const void* object, Size size) {
  int i = count - 1;
  return release_count() == count && release_address(i) == object && release_size(i) == size;
}

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  S* p = new S(3);  // direct-initialization by a constructor
  checks.fail_if("p-v", (p->v != 3 || constructed != 1 || !allocated(p, sizeof(S))) ? true : false);
  delete p;
  checks.fail_if("destroyed-3", (destroyed != 3 || !released(1, allocation_address(0), sizeof(S))) ? true : false);

  S* q = new S{4};  // direct-list-initialization
  Pair* d = new Pair;  // default-initialization: the default constructor
  Pair* r = new Pair(8, 9);
  Pair* s = new Pair{10, 11};
  checks.fail_if("q-v", (q->v != 4 || !allocated(q, sizeof(S)) || d->x != 1 || d->y != 2 || !allocated(d, sizeof(Pair)) ||
      r->x != 8 || r->y != 9 || !allocated(r, sizeof(Pair)) || s->x != 10 || s->y != 11 ||
      !allocated(s, sizeof(Pair))) ? true : false);

  Aggregate* a = new Aggregate{5, 6};  // aggregate initialization
  Aggregate* z = new Aggregate();      // value-initialization: zero
  Aggregate* c = new Aggregate(*a);    // the implicit copy constructor
  checks.fail_if("a-a", (a->a != 5 || a->b != 6 || !allocated(a, sizeof(Aggregate)) || z->a != 0 || z->b != 0 ||
      !allocated(z, sizeof(Aggregate)) || c->a != 5 || c->b != 6 || !allocated(c, sizeof(Aggregate))) ? true : false);

  Defaults* m = new Defaults();  // value-initialization: zero, then the default member initializer
  Defaults* n = new Defaults{};
  Holder* h = new Holder();  // zero-initialized before its implicit default constructor runs
  checks.fail_if("m-a", (m->a != 7 || m->b != 0 || !allocated(m, sizeof(Defaults)) || n->a != 7 || n->b != 0 ||
      !allocated(n, sizeof(Defaults)) || h->p.x != 1 || h->p.y != 2 || h->n != 0 || !allocated(h, sizeof(Holder))) ? true : false);
  const Pair* k = new const Pair;  // const: the user-provided default constructor initializes it
  checks.fail_if("k-x", (k->x != 1 || !allocated(k, sizeof(Pair)) || allocation_count() != 12) ? true : false);

  delete q;
  checks.fail_if("destroyed-7", (destroyed != 7 || !released(2, q, sizeof(S))) ? true : false);
  delete d;
  delete r;
  delete s;
  delete a;
  delete z;
  delete c;
  delete m;
  delete n;
  delete h;
  delete k;  // through a pointer to const
  checks.fail_if("released", (!released(12, k, sizeof(Pair))) ? true : false);

  S* none = nullptr;
  delete none;  // a null pointer: no destructor and no deallocation call
  checks.fail_if("destroyed-7-2", (destroyed != 7 || release_count() != 12 || unsized_releases() != 0) ? true : false);
  const int final_status = constructed == 2 ? 0 : 10;
  checks.check("constructed", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
