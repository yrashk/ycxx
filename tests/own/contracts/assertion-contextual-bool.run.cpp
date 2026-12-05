// [stmt.contract.assert]. A predicate can use an explicit conversion to
// bool, and a successful assertion permits normal continuation.
// FLAGS: -fcontracts
// XFAIL: clang Clang 23 lacks C++26 contracts.
// XFAIL: ycxx assertion statements are unsupported (#326).
struct Predicate {
  int value;
  constexpr explicit operator bool() const { return value == 42; }
};

constexpr int checked(int value) {
  contract_assert(Predicate{value});
  return value;
}

static_assert(checked(42) == 42);
int main() {
  volatile int input = 42;
  return checked(input) != 42;
}
