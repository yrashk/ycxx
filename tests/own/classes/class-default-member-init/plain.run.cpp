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

int main() {
  Braced braced;
  if (braced.slot.key != 1 || braced.slot.value != 2) return 1;
  Empty empty;
  if (empty.slot.key != 0 || empty.slot.value != 0) return 2;
  Copied copied;
  if (copied.slot.key != 3 || copied.slot.value != 4) return 3;
  Functional functional;
  if (functional.slot.key != 5 || functional.slot.value != 6) return 4;
  Constructed constructed;
  if (constructed.sum.total != 9) return 5;
  Parenthesized parenthesized;
  if (parenthesized.sum.total != 13) return 6;
  ByList by_list;  // [over.match.list]/1.1: the initializer-list constructor
  if (by_list.list.count != 3 || by_list.list.total != 6) return 7;

  // Aggregate initialization: the omitted members use their defaults ([dcl.init.aggr]/5.1).
  Mixed mixed{1};
  if (mixed.before != 1 || mixed.slot.key != 7 || mixed.slot.value != 8 || mixed.after != 9) return 8;
  Mixed explicit_{1, {2, 3}};
  if (explicit_.slot.key != 2 || explicit_.slot.value != 3 || explicit_.after != 9) return 9;
  Braced listed{};
  if (listed.slot.key != 1 || listed.slot.value != 2) return 10;
  Braced copy_listed = {};
  if (copy_listed.slot.value != 2) return 11;

  // Value-initialization zero-initializes the members without defaults first ([dcl.init.general]/9).
  Mixed value = Mixed();
  if (value.before != 0 || value.slot.key != 7 || value.after != 9) return 12;

  Outer outer;
  if (outer.inner.slot.key != 10 || outer.inner.slot.value != 11) return 13;
  Holder holder;
  if (holder.held.slot.value != 2 || holder.constructed.sum.total != 9) return 14;
  Elements elements;
  if (elements.pairs[1].key != 3 || elements.pairs[1].value != 4) return 15;
  Braced array[3];
  if (array[2].slot.key != 1 || array[2].slot.value != 2) return 16;
  Braced* heap = new Braced;
  const int from_heap = heap->slot.value;
  delete heap;
  if (from_heap != 2) return 17;
  if (global.slot.key != 1 || global.slot.value != 2) return 18;

  // [class.base.init]/9: a mem-initializer takes precedence over the default.
  Written defaulted;
  if (defaulted.slot.key != 12 || defaulted.slot.value != 13 || defaulted.n != 1) return 19;
  Written initialized(20);
  if (initialized.slot.key != 20 || initialized.slot.value != 20 || initialized.n != 2) return 20;
  return 0;
}
