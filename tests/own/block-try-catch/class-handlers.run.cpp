// CHECKS: unrelated base-first duplicate second-base unmatched nested-10 nested-20 selector-kept
// CHECKS: looped from-handler rethrown
#include "../coverage-checks.h"
// [except.handle]: a try block's handlers of class reference type are tested in order, and the
// first that matches the exception, by its class or an unambiguous public base
// ([except.handle]/3–4), takes it, bound to the exception object itself ([except.handle]/15–16).
// With none matching, the exception goes on to the enclosing try block's handlers, or out of the
// function, after the objects in between are destroyed ([except.throw]/2, [except.ctor]) (#2454).
// REQUIRES: linux
// PARITY: #1930
struct A {
  int a;
};
struct B {
  int b;
};
struct C {
  int c;
};
struct Base {
  int base;
};
struct Derived : Base {
  int derived;
};
struct X {
  int x;
};
struct Both : X, Base {
  int both;
};

int destroyed = 0;
struct Counted {
  ~Counted() { ++destroyed; }
};

void raise(int which) {
  switch (which) {
    case 0: throw A{10};
    case 1: throw B{20};
    case 2: throw C{30};
    case 3: throw Derived{{40}, 41};
    case 4: throw Both{{50}, {51}, 52};
  }
}

// Three unrelated handlers: each exception reaches its own, whatever the type table's order.
int unrelated(int which) {
  try {
    raise(which);
  } catch (A& e) {
    return e.a + 1;
  } catch (const B& e) {
    return e.b + 2;
  } catch (C& e) {
    return e.c + 3;
  }
  return 0;
}

// The first handler that matches wins, a base class's included.
int base_first() {
  try {
    raise(3);
  } catch (Base& e) {
    return e.base;
  } catch (Derived& e) {
    return e.derived;
  }
  return 0;
}
int derived_first() {
  try {
    raise(3);
  } catch (Derived& e) {
    return e.derived;
  } catch (Base& e) {
    return e.base;
  }
  return 0;
}

// The same class twice: the first handler takes it.
int duplicate() {
  try {
    raise(0);
  } catch (A& e) {
    return e.a;
  } catch (const A& e) {
    return -e.a;
  }
  return 0;
}

// A base other than the first: the handler binds to that base subobject.
int second_base() {
  try {
    raise(4);
  } catch (Base& e) {
    return e.base;
  }
  return 0;
}

// No handler here matches: the objects of the frame are destroyed on the way out.
int unmatched_inner(int which) {
  Counted outside;
  try {
    Counted inside;
    raise(which);
  } catch (A& e) {
    return e.a;
  }
  return 0;
}
int unmatched(int which) {
  try {
    return unmatched_inner(which);
  } catch (B& e) {
    return e.b;
  }
}

// Nested try blocks: an exception the inner one does not take goes to the outer one, after the
// objects between them are destroyed; one the inner one takes stays there.
int nested(int which) {
  try {
    Counted between;
    try {
      Counted inside;
      raise(which);
    } catch (A& e) {
      return e.a;
    }
  } catch (B& e) {
    return e.b;
  } catch (C& e) {
    return e.c;
  }
  return 0;
}

// A destructor between an inner and an outer try block that catches its own exception: the
// outer dispatch still sees the selector of the exception that reached it.
struct Recovering {
  ~Recovering() {
    try {
      raise(0);
    } catch (A&) {
      ++destroyed;
    }
  }
};
int selector_kept() {
  try {
    Recovering between;
    try {
      raise(2);
    } catch (A&) {
      return -1;
    }
  } catch (B&) {
    return -2;
  } catch (C& e) {
    return e.c;
  }
  return 0;
}

// The same try block entered again.
int looped() {
  int sum = 0;
  for (int which = 0; which < 3; ++which) {
    try {
      raise(which);
    } catch (A& e) {
      sum += e.a;
    } catch (C& e) {
      sum += e.c;
    } catch (...) {
      sum += 100;
    }
  }
  return sum;
}

// An exception from a handler leaves it, ending its catch, for the outer try block.
struct Tracked {
  int value;
  Tracked(int v) : value(v) {}
  Tracked(const Tracked& other) : value(other.value) {}
  ~Tracked() { ++destroyed; }
};
int from_handler() {
  try {
    try {
      throw Tracked{7};
    } catch (Tracked& t) {
      raise(1);
    }
  } catch (B& e) {
    return e.b;
  }
  return 0;
}

// `throw;` rethrows the handled object itself: a change through the reference is seen outside.
const A* first_address = nullptr;
int rethrown() {
  try {
    try {
      raise(0);
    } catch (A& e) {
      first_address = &e;
      e.a = 77;
      throw;
    }
  } catch (const A& e) {
    return &e == first_address ? e.a : -1;
  }
  return 0;
}

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  checks.fail_if("unrelated", (unrelated(0) != 11 || unrelated(1) != 22 || unrelated(2) != 33) ? true : false);
  checks.fail_if("base-first", (base_first() != 40 || derived_first() != 41) ? true : false);
  checks.fail_if("duplicate", (duplicate() != 10) ? true : false);
  checks.fail_if("second-base", (second_base() != 51) ? true : false);
  destroyed = 0;
  checks.fail_if("unmatched", (unmatched(1) != 20 || destroyed != 2) ? true : false);
  destroyed = 0;
  checks.fail_if("nested-10", (nested(0) != 10 || destroyed != 2) ? true : false);
  destroyed = 0;
  checks.fail_if("nested-20", (nested(1) != 20 || destroyed != 2 || nested(2) != 30 || destroyed != 4) ? true : false);
  destroyed = 0;
  checks.fail_if("selector-kept", (selector_kept() != 30 || destroyed != 1) ? true : false);
  checks.fail_if("looped", (looped() != 140) ? true : false);
  destroyed = 0;
  checks.fail_if("from-handler", (from_handler() != 20 || destroyed != 1) ? true : false);
  checks.fail_if("rethrown", (rethrown() != 77) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
