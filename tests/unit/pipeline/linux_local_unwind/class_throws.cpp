// Class exception objects thrown by ycxx (#2050). Each throw builds its object directly in the
// runtime's exception memory: a prvalue operand is not copied, so the copy constructor's event
// (20 + code) never appears ([except.throw]/3, [dcl.init.general]).
#include "class_throws.hpp"

Problem::~Problem() { note(30 + code); }
int Problem::kind() const { return 1; }
int Overflow::kind() const { return 2; }

extern "C" void throw_problem(int code) { throw Problem(code); }

extern "C" void throw_overflow(int code) { throw Overflow(code); }

extern "C" void throw_counted(int code) { throw Counted(code); }

namespace {
Counted make(int code) { return Counted(code); }

template <class Make>
[[noreturn]] void raise_with(Make&& make) {
  throw static_cast<Make&&>(make)();
}

int checked(int code) {
  may_throw(code);
  return code;
}
}  // namespace

extern "C" void throw_made(int code) { throw make(code); }

// libycxx's raise passes a lambda that returns a polymorphic class; a lambda's polymorphic result
// has no native code yet (#2360).
extern "C" void throw_raised(int code) {
  raise_with([code] { return Counted(code); });
}

extern "C" void throw_failing(int code) { throw Counted(checked(code)); }

extern "C" void throw_tagged(int code) { throw Tagged(code); }

extern "C" void throw_remote(int code) { throw Remote(code); }
