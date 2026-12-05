// [stmt.if]/5: only constant evaluation takes an `if consteval` arm. A throw of a class with a
// user-provided copy constructor and destructor there compiles into a run-time function that
// never reaches it, as libycxx's `__raise_std` has it.
struct Problem {
  int code;
  constexpr explicit Problem(int c) : code(c) {}
  constexpr Problem(const Problem& other) : code(other.code) {}
  constexpr ~Problem() {}
};

constexpr int checked(int value) {
  if consteval {
    if (value < 0) throw Problem(value);
  }
  return value;
}

static_assert(checked(3) == 3);

int main(int argc, char**) { return checked(argc) - 1; }
