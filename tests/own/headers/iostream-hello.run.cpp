// #776: <iostream> hello, compiled by ycxx and linked with libycxx's GCC-built runtime. Before
// main, each unit's ios_base::Init builds the standard streams in the runtime, which looks up
// facets in the classic locale. That locale was built by a constructor the program also defined
// (inline) and which, on arm64 Darwin, GCC and ycxx pass arguments to differently (#1899).
// REQUIRES: darwin
// PARITY: #468 the Linux header matrix has not reached <iostream>
// STDOUT: hello 42
#include <iostream>

int main() { std::cout << "hello " << 42 << '\n'; }
