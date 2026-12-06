// CHECKS: braced-slot-key empty-slot-key copied-slot-key functional-slot-key
// CHECKS: constructed-sum-total parenthesized-sum-total by-list-list-count mixed-before
// CHECKS: explicit-slot-key listed-slot-key copy-listed-slot-value value-before
// CHECKS: outer-inner-slot-key holder-held-slot-value elements-pairs-1-key array-2-slot-key
// CHECKS: from-heap global-slot-key defaulted-slot-key initialized-slot-key
#include "../../coverage-checks.h"
// [class.mem.general], [class.base.init]/9, [class.default.ctor]/4, [dcl.init.aggr]/5.1: a
// default member initializer of class type initializes its member as written, in the implicit
// default constructor, in a constructor that does not mem-initialize the member, and for an
// omitted element of aggregate initialization (#118).
#include <initializer_list>

struct KV { int key; int value; };
struct Sum {
  int total = 0;
  Sum(int a, int b) : total(a + b) {}
};
struct Listed {
  int count = 0, total = 0;
  Listed(std::initializer_list<int> values) : count(int(values.size())) {
    for (int v : values) total += v;
  }
  Listed(int a, int b) : count(-a), total(-b) {}
};

struct Braced { KV slot{1, 2}; };
struct Empty { KV slot{}; };
struct Copied { KV slot = {3, 4}; };
struct Functional { KV slot = KV{5, 6}; };
struct Constructed { Sum sum{4, 5}; };
struct Parenthesized { Sum sum = Sum(6, 7); };
struct ByList { Listed list{1, 2, 3}; };
struct Mixed { int before; KV slot{7, 8}; int after = 9; };
struct Outer { struct Inner { KV slot{10, 11}; } inner; };
struct Holder { Braced held; Constructed constructed; };
struct Elements { KV pairs[2]{{1, 2}, {3, 4}}; };
struct Written {
  KV slot{12, 13};
  int n;
  Written() : n(1) {}
  Written(int v) : slot{v, v}, n(2) {}
};

Braced global;

using Coverage = ycxx_test::Checks<20>;

static int exercise(Coverage& checks) {
  Braced braced;
  checks.fail_if("braced-slot-key", (braced.slot.key != 1 || braced.slot.value != 2) ? true : false);
  Empty empty;
  checks.fail_if("empty-slot-key", (empty.slot.key != 0 || empty.slot.value != 0) ? true : false);
  Copied copied;
  checks.fail_if("copied-slot-key", (copied.slot.key != 3 || copied.slot.value != 4) ? true : false);
  Functional functional;
  checks.fail_if("functional-slot-key", (functional.slot.key != 5 || functional.slot.value != 6) ? true : false);
  Constructed constructed;
  checks.fail_if("constructed-sum-total", (constructed.sum.total != 9) ? true : false);
  Parenthesized parenthesized;
  checks.fail_if("parenthesized-sum-total", (parenthesized.sum.total != 13) ? true : false);
  ByList by_list;  // [over.match.list]/1.1: the initializer-list constructor
  checks.fail_if("by-list-list-count", (by_list.list.count != 3 || by_list.list.total != 6) ? true : false);

  // Aggregate initialization: the omitted members use their defaults ([dcl.init.aggr]/5.1).
  Mixed mixed{1};
  checks.fail_if("mixed-before", (mixed.before != 1 || mixed.slot.key != 7 || mixed.slot.value != 8 || mixed.after != 9) ? true : false);
  Mixed explicit_{1, {2, 3}};
  checks.fail_if("explicit-slot-key", (explicit_.slot.key != 2 || explicit_.slot.value != 3 || explicit_.after != 9) ? true : false);
  Braced listed{};
  checks.fail_if("listed-slot-key", (listed.slot.key != 1 || listed.slot.value != 2) ? true : false);
  Braced copy_listed = {};
  checks.fail_if("copy-listed-slot-value", (copy_listed.slot.value != 2) ? true : false);

  // Value-initialization zero-initializes the members without defaults first ([dcl.init.general]/9).
  Mixed value = Mixed();
  checks.fail_if("value-before", (value.before != 0 || value.slot.key != 7 || value.after != 9) ? true : false);

  Outer outer;
  checks.fail_if("outer-inner-slot-key", (outer.inner.slot.key != 10 || outer.inner.slot.value != 11) ? true : false);
  Holder holder;
  checks.fail_if("holder-held-slot-value", (holder.held.slot.value != 2 || holder.constructed.sum.total != 9) ? true : false);
  Elements elements;
  checks.fail_if("elements-pairs-1-key", (elements.pairs[1].key != 3 || elements.pairs[1].value != 4) ? true : false);
  Braced array[3];
  checks.fail_if("array-2-slot-key", (array[2].slot.key != 1 || array[2].slot.value != 2) ? true : false);
  Braced* heap = new Braced;
  const int from_heap = heap->slot.value;
  delete heap;
  checks.fail_if("from-heap", (from_heap != 2) ? true : false);
  checks.fail_if("global-slot-key", (global.slot.key != 1 || global.slot.value != 2) ? true : false);

  // [class.base.init]/9: a mem-initializer takes precedence over the default.
  Written defaulted;
  checks.fail_if("defaulted-slot-key", (defaulted.slot.key != 12 || defaulted.slot.value != 13 || defaulted.n != 1) ? true : false);
  Written initialized(20);
  checks.fail_if("initialized-slot-key", (initialized.slot.key != 20 || initialized.slot.value != 20 || initialized.n != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
