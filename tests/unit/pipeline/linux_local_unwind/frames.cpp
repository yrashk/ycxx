// Exceptions through ycxx frames with nothing to destroy (#1931): inline member functions,
// inline functions, template instantiations and closures. Each frame is described with no
// landing pad, so the exception passes through it to the peer's handler. `may_throw` throws
// `at` when it is the peer's chosen one.
extern "C" void may_throw(int at);

namespace {
struct Poker {
  int base;
  void poke(int at) { may_throw(at + base); }  // an inline member function
};
}  // namespace

inline int relay(int at) {
  may_throw(at);
  return at;
}

template <class T>
T twice(T at) {
  may_throw(int(at));
  return at * 2;
}

extern "C" int through_member(int at) {
  Poker{0}.poke(at);
  return 1;
}

extern "C" int through_inline(int at) { return relay(at) + 1; }

extern "C" int through_template(int at) { return twice(at) + twice(long(at)); }

extern "C" int through_lambda(int at) {
  auto call = [at](int extra) { may_throw(at + extra); };
  call(0);
  return 1;
}

// A frame whose landing pad destroys its local, called through frames that have none.
namespace {
struct Counted {
  int* count;
  ~Counted() { ++*count; }
};
}  // namespace

inline void counted(int* count, int at) {
  Counted c{count};
  may_throw(at);
}

extern "C" int through_nested(int* count, int at) {
  counted(count, at);
  return relay(at);
}

// A throw-expression in frames with nothing to destroy and no landing pad (#2162).
inline int checked(int at) {
  if (at > 9) throw at;
  return at;
}

extern "C" int thrown_through(int at) {
  if (at == 9) throw 9;
  return checked(at) + 1;
}
