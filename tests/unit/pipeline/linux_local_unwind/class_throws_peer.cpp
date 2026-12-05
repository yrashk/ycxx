// The native side of class_throws (#2050): it catches ycxx's class exception objects and checks
// the events their constructors and destructors log. The same checks run against the peer
// compiler's own build of class_throws.cpp, the oracle.
#include "class_throws.hpp"

namespace {
int events[16];
int count = 0;
int chosen = -1;

// Whether the log holds exactly `expected`, then clears it.
template <int N>
bool logged(const int (&expected)[N]) {
  bool same = count == N;
  for (int i = 0; same && i < N; ++i) same = events[i] == expected[i];
  count = 0;
  return same;
}
bool empty() {
  const bool same = count == 0;
  count = 0;
  return same;
}
}  // namespace

extern "C" void note(int event) {
  if (count < 16) events[count] = event;
  ++count;
}

extern "C" void may_throw(int at) {
  if (at == chosen) throw at;
}

Remote::~Remote() { note(50 + code); }

int main() {
  // A polymorphic class with its key function in ycxx's unit, caught by reference: built once,
  // never copied, destroyed after the handler.
  try {
    throw_problem(3);
    return 1;
  } catch (const Problem& p) {
    if (p.code != 3 || p.kind() != 1 || !logged({13})) return 2;
  }
  if (!logged({33})) return 3;

  // A derived class, caught as its base.
  try {
    throw_overflow(4);
    return 4;
  } catch (Problem& p) {
    if (p.code != 4 || p.kind() != 2 || !logged({14})) return 5;
  }
  if (!logged({34})) return 6;

  // A class without virtual functions whose destructor the runtime calls.
  try {
    throw_counted(5);
    return 7;
  } catch (const Counted& c) {
    if (c.code != 5 || !empty()) return 8;
  }
  if (!logged({45})) return 9;

  // A call's class prvalue.
  try {
    throw_made(6);
    return 10;
  } catch (const Counted& c) {
    if (c.code != 6 || !empty()) return 11;
  }
  if (!logged({46})) return 12;

  // Through a function template that calls a lambda, as libycxx's raise does.
  try {
    throw_raised(7);
    return 13;
  } catch (const Problem& p) {
    if (p.code != 7 || p.kind() != 1 || !logged({17})) return 14;
  }
  if (!logged({37})) return 15;

  // The constructor's argument throws first: no object is built or destroyed, and the int
  // arrives as thrown.
  chosen = 8;
  try {
    throw_failing(8);
    return 16;
  } catch (int at) {
    if (at != 8 || !empty()) return 17;
  } catch (...) {
    return 18;
  }
  chosen = -1;
  try {
    throw_failing(9);
    return 19;
  } catch (const Counted& c) {
    if (c.code != 9 || !empty()) return 20;
  }
  if (!logged({49})) return 21;

  // A class with two bases, caught as the one not at offset zero.
  try {
    throw_tagged(10);
    return 22;
  } catch (const Text& t) {
    if (t.text != 11) return 23;
  }

  // A polymorphic class whose type_info and destructor are this unit's.
  try {
    throw_remote(11);
    return 24;
  } catch (const Remote& r) {
    if (r.code != 11 || !empty()) return 25;
  }
  if (!logged({61})) return 26;

  // A class with a virtual base, caught as that base and as its nonvirtual one.
  try {
    throw_shared(12);
    return 27;
  } catch (const Text& t) {
    if (t.text != 14) return 28;
  }
  try {
    throw_shared(13);
    return 29;
  } catch (const Code& c) {
    if (c.code != 13) return 30;
  }
  return 0;
}
