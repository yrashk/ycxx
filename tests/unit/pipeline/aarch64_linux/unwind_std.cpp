// libycxx's <stdexcept> classes thrown by its runtime hook (ycxx/core/error.hpp) through a ycxx
// frame with a local to destroy, for GCC's handlers to catch by reference.
#include <ycxx/core/error.hpp>

int destroyed;
struct Guard {
  int id;
  ~Guard() { destroyed = destroyed * 10 + id; }
};

int std_thrower(int kind) {
  Guard g{4};
  if (kind == 1) __ycxx::__detail::__throw_std(ycxx_error_runtime_error, "runtime");
  if (kind == 2) __ycxx::__detail::__throw_std(ycxx_error_out_of_range, "out of range");
  return 0;
}

int peer_catch_std(int);

int main() {
  if (peer_catch_std(0) != 0 || destroyed != 4) return 1;
  destroyed = 0;
  if (peer_catch_std(1) != 1 || destroyed != 4) return 2;
  destroyed = 0;
  if (peer_catch_std(2) != 2 || destroyed != 4) return 3;
  return 0;
}
