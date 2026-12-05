#undef NDEBUG
#define NDEBUG
#include <cassert>
[[maybe_unused]] void f([[maybe_unused]] bool thing1,
                        [[maybe_unused]] bool thing2) {
  [[maybe_unused]] bool b = thing1 && thing2;
  assert(b);
#ifdef NDEBUG
  goto x;
#endif
  [[maybe_unused]] x:
}

[[maybe_unused]] void unmarked([[maybe_unused]] bool thing1,
                               [[maybe_unused]] bool thing2) {
  bool b = thing1 && thing2; //! warning
  assert(b);
#ifdef NDEBUG
  goto x;
#endif
  x:
}
