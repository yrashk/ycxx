// CHECKS: via-writer s-round-trip s-inherited w-write back
#include "../../coverage-checks.h"
// #1154 [temp.inst], Itanium C++ ABI §2.5.2: a class template specialization with two dynamic
// bases gets weak primary and secondary tables and weak this-adjusting entries where it is
// constructed; an implicit `this` call to the secondary base's function converts `this` to it.
// EXIT: 0

struct Reader { virtual int read() { return 1; } virtual ~Reader() {} int r = 1; };
struct Writer { virtual int write(int v) { return v; } virtual ~Writer() {} int w = 2; };

template <class T> struct Stream : Reader, Writer {
  T state{};
  int write(int v) override { state = T(v); return v * 2; }
  int read() override { return int(state) + w; }
  int round_trip(int v) { return write(v) + read(); }  // `this` to Writer for the virtual call
  int inherited() { return Writer::write(5) + Reader::read(); }
};

int via_writer(Writer& w, int v) { return w.write(v); }
int via_reader(Reader* r) { return r->read(); }

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  Stream<long> s;
  checks.fail_if("via-writer", (via_writer(s, 7) != 14 || s.state != 7 || via_reader(&s) != 9) ? true : false);
  checks.fail_if("s-round-trip", (s.round_trip(3) != 6 + 5) ? true : false);
  checks.fail_if("s-inherited", (s.inherited() != 5 + 1) ? true : false);
  Stream<int> i;
  Writer* w = &i;
  checks.fail_if("w-write", (w->write(4) != 8) ? true : false);
  Stream<int>* back = static_cast<Stream<int>*>(w);
  checks.fail_if("back", (back != &i || back->read() != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
