// [basic.contract.eval]. Under terminating semantics, a violated contract
// in manifest constant evaluation makes the program ill-formed.
// FLAGS: -fcontracts
// XFAIL: clang Clang 23 lacks C++26 contracts.
// XFAIL: ycxx assertion statements are unsupported (#326).
constexpr int checked(int value) {
  contract_assert(value > 0); //! error[gcc]
  return value;
}

static_assert(checked(1) == 1);
constexpr int invalid = checked(0); //! error[ycxx] //! error[clang]
