// [basic.contract.eval], [basic.contract.handler]. With GCC's default
// enforce semantics, a false assertion invokes the replacement handler.
// FLAGS: -fcontracts
// XFAIL: clang Clang 23 lacks C++26 contracts.
// XFAIL: ycxx cannot lower assertion violations to the contract handler (#326).
#include <contracts>

extern "C" void _Exit(int) noexcept;
unsigned assertion_line;

void handle_contract_violation(const std::contracts::contract_violation& violation) {
  const bool matches = violation.kind() == std::contracts::assertion_kind::assert
                       && violation.is_terminating()
                       && violation.location().line() == assertion_line;
  _Exit(matches ? 0 : 2);
}

int main(int argc, char**) {
  assertion_line = __LINE__ + 1;
  contract_assert(argc == 42);
  return 1;
}
