// CHECKS: no-exception rethrown handled nested-scope inner-rethrow last-call handler-throws
// CHECKS: handler-throws-nested after-handler many-calls loop frame-flag temporaries
// CHECKS: exceptions-freed
#include "../coverage-checks.h"
// The shape of a coroutine's replacement body ([dcl.fct.def.coroutine]/5) in one ordinary
// function (#2608): a try block with many potentially-throwing calls and locals with non-trivial
// destructors, a catch (...) handler that rethrows with `throw;` ([expr.throw]/4) while a flag is
// unset and otherwise calls a function that may itself throw, and more code after the handler.
// The try block's objects are destroyed before the handler runs ([except.ctor]/1); an exception
// leaving the handler ends it and destroys the handled exception ([except.handle]/16,
// [except.throw]/4), then unwinds the rest of the frame ([except.throw]/2).
// REQUIRES: linux
// PARITY: #1930
int live_problems = 0;
struct Problem {
  int code;
  explicit Problem(int c) : code(c) { ++live_problems; }
  Problem(const Problem& p) : code(p.code) { ++live_problems; }
  ~Problem() { --live_problems; }
};

char trace[512];
int trace_len = 0;
void note(char kind, char id) {
  if (trace_len + 4 > static_cast<int>(sizeof trace)) return;
  trace[trace_len++] = kind;
  trace[trace_len++] = id;
  trace[trace_len++] = ' ';
  trace[trace_len] = 0;
}
bool traced(const char* expected) {
  int i = 0;
  for (; expected[i] && i < trace_len; ++i)
    if (expected[i] != trace[i]) return false;
  return expected[i] == 0 && i == trace_len;
}

struct Obj {
  char id;
  explicit Obj(char i) : id(i) { note('+', id); }
  Obj(const Obj&) = delete;
  int with(int v) const { return v; }
  ~Obj() { note('-', id); }
};

int step(int i, int throw_at) {
  note('s', static_cast<char>('0' + i));
  if (i == throw_at) throw Problem(i);
  return i;
}

// As a promise's unhandled_exception(): it may throw, with a local of its own to destroy.
void handler_call(bool throws) {
  note('h', throws ? 'T' : 'n');
  Obj local('L');
  if (throws) throw Problem(90);
}

void final_call(int throw_at) { step(9, throw_at); }

int shape(int throw_at, bool handler_throws) {
  int sum = 0;
  bool resumed = false;
  Obj frame('f');
  try {
    Obj a('a');
    sum += step(0, throw_at);
    resumed = true;
    sum += step(1, throw_at);
    {
      Obj b('b');
      sum += step(2, throw_at);
      Obj c('c');
      sum += step(3, throw_at);
      try {
        Obj n('n');
        sum += step(4, throw_at);
      } catch (...) {
        note('i', 'x');
        throw;
      }
    }
    Obj d('d');
    sum += step(5, throw_at);
    sum += step(6, throw_at);
  } catch (...) {
    note('k', resumed ? 'r' : 'u');
    if (!resumed) throw;
    handler_call(handler_throws);
  }
  Obj z('z');
  final_call(throw_at);
  return sum;
}

int run(int throw_at, bool handler_throws) {
  trace_len = 0;
  trace[0] = 0;
  try {
    return shape(throw_at, handler_throws);
  } catch (Problem& p) {
    note('E', static_cast<char>('0' + p.code % 10));
    return -p.code;
  }
}

// Many calls, each with its own call site, between the try block's objects.
int many(int throw_at) {
  int sum = 0;
  bool resumed = false;
  try {
    Obj a('a');
    sum += step(0, throw_at);
    resumed = true;
    sum += step(1, throw_at) + step(1, throw_at) + step(1, throw_at) + step(1, throw_at);
    sum += step(2, throw_at) + step(2, throw_at) + step(2, throw_at) + step(2, throw_at);
    Obj b('b');
    sum += step(3, throw_at) + step(3, throw_at) + step(3, throw_at) + step(3, throw_at);
    sum += step(4, throw_at) + step(4, throw_at) + step(4, throw_at) + step(4, throw_at);
    Obj c('c');
    sum += step(5, throw_at) + step(5, throw_at) + step(5, throw_at) + step(5, throw_at);
    sum += step(6, throw_at) + step(6, throw_at) + step(6, throw_at) + step(6, throw_at);
    Obj d('d');
    sum += step(7, throw_at) + step(7, throw_at) + step(7, throw_at) + step(7, throw_at);
    sum += step(8, throw_at) + step(8, throw_at) + step(8, throw_at) + step(8, throw_at);
  } catch (...) {
    if (!resumed) throw;
    handler_call(false);
    sum = -1;
  }
  Obj z('z');
  return sum;
}

// A loop of throwing calls in the try block, as a coroutine body's.
int loop(int throw_at) {
  bool resumed = false;
  int count = 0;
  try {
    step(0, -1);
    resumed = true;
    for (int i = 1; i < 8; ++i) {
      Obj o(static_cast<char>('0' + i));
      count += step(i, throw_at) > 0 ? 1 : 0;
    }
  } catch (...) {
    if (!resumed) throw;
    handler_call(false);
  }
  return count;
}

// The flag and the objects live in a frame reached through a pointer, as a coroutine frame's.
struct Frame {
  bool resumed = false;
  int state = 0;
};
void body(Frame* f, int throw_at) {
  try {
    Obj a('a');
    step(0, throw_at);
    f->resumed = true;
    f->state = 1;
    step(1, throw_at);
    f->state = 2;
  } catch (...) {
    if (!f->resumed) throw;
    f->state += 10;
    handler_call(throw_at == 1);
  }
  f->state += 100;
}
int frame_flag(int throw_at) {
  Frame f;
  try {
    body(&f, throw_at);
  } catch (...) {
    return -f.state - 1000 * (f.resumed ? 1 : 0);
  }
  return f.state;
}

// Temporaries pending across the throwing calls, and the handler in a member function calling
// another member, as a promise's.
struct Promise {
  bool resumed = false;
  int handled = 0;
  void unhandled_exception(bool throws) {
    ++handled;
    if (throws) throw Problem(7);
  }
  int body(int throw_at, bool throws) {
    int sum = 0;
    try {
      sum += Obj('t').with(step(0, throw_at));
      resumed = true;
      sum += Obj('u').with(Obj('v').with(step(2, throw_at)));
    } catch (...) {
      if (!resumed) throw;
      unhandled_exception(throws);
    }
    Obj z('z');
    return sum + step(3, throw_at);
  }
};
int temporaries(int throw_at, bool throws) {
  trace_len = 0;
  trace[0] = 0;
  Promise p;
  try {
    return p.body(throw_at, throws) * 10 + p.handled;
  } catch (Problem& e) {
    return -e.code * 10 - p.handled;
  }
}

using Coverage = ycxx_test::Checks<14>;

static int exercise(Coverage& checks) {
  checks.check("no-exception",
               run(-1, false) == 21 &&
                   traced("+f +a s0 s1 +b s2 +c s3 +n s4 -n -c -b +d s5 s6 -d -a +z s9 -z -f "));
  checks.check("rethrown", run(0, false) == 0 && traced("+f +a s0 -a ku -f E0 "));
  checks.check("handled", run(1, false) == 0 && traced("+f +a s0 s1 -a kr hn +L -L +z s9 -z -f "));
  checks.check("nested-scope",
               run(3, false) == 3 && traced("+f +a s0 s1 +b s2 +c s3 -c -b -a kr hn +L -L +z s9 -z -f "));
  checks.check("inner-rethrow",
               run(4, false) == 6 &&
                   traced("+f +a s0 s1 +b s2 +c s3 +n s4 -n ix -c -b -a kr hn +L -L +z s9 -z -f "));
  checks.check("last-call",
               run(6, false) == 15 &&
                   traced("+f +a s0 s1 +b s2 +c s3 +n s4 -n -c -b +d s5 s6 -d -a kr hn +L -L +z s9 -z -f "));
  checks.check("handler-throws", run(2, true) == -90 && traced("+f +a s0 s1 +b s2 -b -a kr hT +L -L -f E0 "));
  checks.check("handler-throws-nested",
               run(4, true) == -90 &&
                   traced("+f +a s0 s1 +b s2 +c s3 +n s4 -n ix -c -b -a kr hT +L -L -f E0 "));
  checks.check("after-handler",
               run(9, false) == -9 &&
                   traced("+f +a s0 s1 +b s2 +c s3 +n s4 -n -c -b +d s5 s6 -d -a +z s9 -z -f E9 "));

  trace_len = 0;
  bool many_ok = many(-1) == 144;
  for (int at = 1; at <= 8; ++at) many_ok = many(at) == -1 && many_ok;
  int rethrown = 0;
  try {
    many(0);
  } catch (Problem& p) {
    rethrown = p.code + 1;
  }
  checks.check("many-calls", many_ok && rethrown == 1);

  trace_len = 0;
  const bool loop_ok = loop(-1) == 7 && loop(5) == 4;
  checks.check("loop", loop_ok && traced("s0 +1 s1 -1 +2 s2 -2 +3 s3 -3 +4 s4 -4 +5 s5 -5 +6 s6 -6 +7 s7 -7 "
                                         "s0 +1 s1 -1 +2 s2 -2 +3 s3 -3 +4 s4 -4 +5 s5 -5 hn +L -L "));

  checks.check("frame-flag",
               frame_flag(-1) == 102 && frame_flag(0) == 0 && frame_flag(1) == -1011);
  bool temporaries_ok = temporaries(-1, false) == 50 && traced("+t s0 -t +u +v s2 -v -u +z s3 -z ");
  temporaries_ok = temporaries(0, false) == 0 && traced("+t s0 -t ") && temporaries_ok;
  temporaries_ok = temporaries(2, false) == 31 && traced("+t s0 -t +u +v s2 -v -u +z s3 -z ") && temporaries_ok;
  temporaries_ok = temporaries(2, true) == -71 && traced("+t s0 -t +u +v s2 -v -u ") && temporaries_ok;
  temporaries_ok = temporaries(3, false) == -30 && temporaries_ok;
  checks.check("temporaries", temporaries_ok);
  const int final_status = live_problems == 0 ? 0 : 1;
  checks.check("exceptions-freed", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
