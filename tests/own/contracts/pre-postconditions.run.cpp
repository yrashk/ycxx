// [dcl.contract.func], [dcl.contract.res]. The postcondition can use the
// result binding together with the function's parameter.
// FLAGS: -fcontracts
// XFAIL: clang Clang 23 lacks C++26 contracts.
// XFAIL: ycxx function contract specifiers are unsupported (#326).
int step(const int value) pre(value > 0) post(result : result == value + 2) {
  return value + 2;
}

int main() {
  volatile int input = 40;
  return step(input) != 42;
}
