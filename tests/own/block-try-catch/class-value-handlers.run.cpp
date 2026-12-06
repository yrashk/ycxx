// CHECKS: int int-2 qualified-alias-copy
#include "../coverage-checks.h"
// A value handler copies the exception object or its matching base subobject ([except.handle]).
// REQUIRES: linux
// PARITY: #1930

struct Exact {
  int value;
};

void raise_exact() { throw Exact{17}; }

int exact_copy() {
  try {
    try {
      raise_exact();
    } catch (Exact local) {
      if (local.value != 17) return 1;
      local.value = 29;
      throw;
    }
  } catch (const Exact& original) {
    // Rethrowing observes the original exception, which the handler's copy cannot change.
    return original.value == 17 ? 0 : 2;
  }
  return 3;
}

struct First {
  int prefix;
};
struct Base {
  int value;
};
struct Derived : First, Base {
  int suffix;
};

void raise_derived() { throw Derived{{11}, {23}, 37}; }

int base_copy() {
  try {
    raise_derived();
  } catch (Base local) {
    return local.value == 23 ? 0 : 4;
  }
  return 5;
}

struct WithCopy {
  int value;
  WithCopy(int v) : value(v) {}
  WithCopy(const WithCopy& other) : value(other.value + 1) {}
};

struct QualifiedDerived : WithCopy {
  QualifiedDerived() : WithCopy(41) {}
};

using ReadOnly = const WithCopy;

int qualified_alias_copy() {
  try {
    throw QualifiedDerived{};
  } catch (ReadOnly local) {
    // The typedef qualifies the handler parameter copied from the matching base.
    return local.value == 42 ? 0 : 6;
  }
  return 7;
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  if (int result = exact_copy()) {
    checks.check("int", false);
    return result;
  }
  checks.check("int", true);
  if (int result = base_copy()) {
    checks.check("int-2", false);
    return result;
  }
  checks.check("int-2", true);
  const int final_status = qualified_alias_copy();
  checks.check("qualified-alias-copy", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
