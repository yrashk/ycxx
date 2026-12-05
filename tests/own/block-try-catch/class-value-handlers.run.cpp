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

int main() {
  if (int result = exact_copy()) return result;
  return base_copy();
}
