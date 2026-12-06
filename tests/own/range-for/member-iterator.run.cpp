// CHECKS: sum-15 increments-5 l-data-0 increments-0 sum-1
#include "../coverage-checks.h"
// ι (#298): range-based for over a class whose begin() and end() return a user-defined iterator
// class with operator*, prefix operator++ and operator!=; the loop uses exactly those
// ([stmt.ranged]/1: `__begin != __end`, `++__begin`, `*__begin`). The iterator counts its
// increments and comparisons; an empty range runs the body zero times.
// EXIT: 0
int increments = 0;
int compares = 0;

struct Iter {
  int* p;
  int& operator*() const { return *p; }
  Iter& operator++() {
    ++increments;
    ++p;
    return *this;
  }
  bool operator!=(const Iter& o) const {
    ++compares;
    return p != o.p;
  }
};

struct List {
  int data[5];
  int size;
  List() : size(5) {
    for (int i = 0; i < 5; ++i) data[i] = i + 1;
  }
  Iter begin() { return Iter{data}; }
  Iter end() { return Iter{data + size}; }
};

// An iterator that yields values rather than references.
struct CountIter {
  int v;
  int operator*() const { return v * v; }
  CountIter& operator++() {
    ++v;
    return *this;
  }
  bool operator!=(CountIter o) const { return v != o.v; }
};

struct Squares {
  int lo;
  int hi;
  CountIter begin() const { return CountIter{lo}; }
  CountIter end() const { return CountIter{hi}; }
};

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  List l;
  int sum = 0;
  for (int x : l) sum += x;
  checks.fail_if("sum-15", (sum != 15) ? true : false);
  checks.fail_if("increments-5", (increments != 5 || compares != 6) ? true : false);

  for (int& x : l) x = -x;
  checks.fail_if("l-data-0", (l.data[0] != -1 || l.data[4] != -5) ? true : false);

  l.size = 0;
  increments = 0;
  compares = 0;
  for (int x : l) return 4 + x;
  checks.fail_if("increments-0", (increments != 0 || compares != 1) ? true : false);

  Squares s{1, 4};
  sum = 0;
  for (int x : s) sum += x;
  checks.fail_if("sum-1", (sum != 1 + 4 + 9) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
