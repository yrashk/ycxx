// Throw-expressions in frames with objects to destroy (#2162): the exception unwinds the frame
// through its landing pads ([except.throw], [except.ctor]/2). Each scenario logs a destruction
// as `*log = *log * 10 + id`; `n` picks the throw.
extern "C" void raise_at(int);
extern "C" int raise_value(int);

namespace {
struct Logged {
  int* log;
  int id;
  ~Logged() { *log = *log * 10 + id; }
};
}  // namespace

// A class the peer catches by reference: one public `int`, thrown as a braced prvalue. The peer
// counts it as 1000 + its code.
struct Thrown {
  int code;
};
#if defined(__x86_64__)
#define THROWN(code) (Thrown{code})
#else
// PARITY: #639: only x86-64 Linux throws a class object (`hosted_trivial_class_throw`), so
// AArch64 Linux throws the `int` the peer reports for it.
#define THROWN(code) (1000 + (code))
#endif

// Locals in nested scopes, a throw in each.
extern "C" void thrown_locals(int* log, int n) {
  Logged a{log, 1};
  {
    Logged b{log, 2};
    if (n == 1) throw 11;
  }
  Logged c{log, 3};
  if (n == 2) throw 12;
}

// A class exception object.
extern "C" void thrown_class(int* log, int n) {
  Logged a{log, 4};
  if (n == 3) throw THROWN(13);
}

// The operand calls a function that may throw first, with the same objects pending.
extern "C" void thrown_operand(int* log, int n) {
  Logged a{log, 5};
  throw raise_value(n) + 13;
}

// A throw with nothing left to destroy, in a frame whose call has a landing pad.
extern "C" void thrown_after(int* log, int n) {
  {
    Logged a{log, 6};
    raise_at(n);
  }
  if (n == 5) throw 15;
}

// A constructor's completed member and base, and its own local.
namespace {
struct Base {
  Logged first;
};
struct Built : Base {
  Logged second;
  Built(int* log, int n) : Base{{log, 7}}, second{log, 8} {
    Logged local{log, 9};
    if (n == 6) throw THROWN(16);
  }
};
}  // namespace

// `outer` gives the caller's frame a landing pad: x86-64 Linux describes no frame without one
// (#1931).
extern "C" void thrown_constructor(int* log, int n) {
  Logged outer{log, 1};
  Built built(log, n);
  *log = *log * 10;
}
