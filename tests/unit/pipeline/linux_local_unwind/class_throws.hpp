// The exception classes ycxx throws in class_throws.cpp and the peer catches in
// class_throws_peer.cpp (#2050): each is built in place in the runtime's exception memory
// ([except.throw]), carries its type_info, and is destroyed by the runtime after its handler.
#pragma once

extern "C" void note(int event);       // the peer's event log
extern "C" void may_throw(int at);     // the peer throws `at` as an int when it is chosen

// A polymorphic base with its key function in class_throws.cpp, so ycxx defines its type_info.
struct Problem {
  int code;
  explicit Problem(int c) : code(c) { note(10 + c); }
  Problem(const Problem& other) : code(other.code) { note(20 + code); }
  virtual ~Problem();
  virtual int kind() const;
};

// Derived and caught as its base: the handler matches through the base's type_info.
struct Overflow : Problem {
  explicit Overflow(int c) : Problem(c) {}
  int kind() const override;
};

// No virtual functions, a user-provided destructor, and no key function: every unit that
// throws it defines its type_info.
struct Counted {
  int code;
  explicit Counted(int c) : code(c) {}
  Counted(const Counted& other) : code(other.code) {}
  ~Counted() { note(40 + code); }
};

extern "C" void throw_problem(int code);
extern "C" void throw_overflow(int code);
extern "C" void throw_counted(int code);
extern "C" void throw_made(int code);         // from a call's class prvalue
extern "C" void throw_raised(int code);       // through a template that calls a lambda, as libycxx's raise does
extern "C" void throw_failing(int code);      // the constructor's argument throws an int first
