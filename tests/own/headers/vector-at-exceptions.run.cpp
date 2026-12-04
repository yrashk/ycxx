// #2050: with __cpp_exceptions defined, vector::at throws std::out_of_range from libycxx's
// runtime ([sequence.reqmts]). Until ycxx's handlers catch class objects (#2184), the abort from
// std::terminate observes it: it runs once the exception finds no handler ([except.terminate]).
// FLAGS: -D__cpp_exceptions=199711L
// EXIT: 42
// REQUIRES: linux
// PARITY: #1930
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
