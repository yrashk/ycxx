// #2050: with __cpp_exceptions defined, as it is on Linux, vector::at throws std::out_of_range
// from libycxx's runtime ([sequence.reqmts]). Until ycxx's handlers catch class objects by type
// (#89), the abort from std::terminate observes it: it runs once the exception finds no handler
// ([except.terminate]).
// EXIT: 42
// REQUIRES: linux
// PARITY: #1930
#ifndef __cpp_exceptions
#error the headers would take their no-exceptions paths
#endif
#include <csignal>
#include <cstdlib>
#include <vector>

extern "C" void aborted(int) { std::_Exit(42); }

int main(int argc, char**) {
  std::signal(SIGABRT, aborted);
  std::vector<int> v{1, 2, 3};
  if (v.at(1) != 2) return 1;
  return v.at(static_cast<unsigned>(argc) + 6);
}
