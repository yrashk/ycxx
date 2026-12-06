// CHECKS: guarded rethrown escaped left handler-local nested thrown-here flag state calls
#include "../coverage-checks.h"
// [except.handle]: a catch (...) handler takes every exception from its try block's compound
// statement, after the objects created there are destroyed ([except.ctor]/1); `throw;` in it
// rethrows the handled exception ([expr.throw]/4), and the handler ends however it is left
// ([except.handle]/16). The shapes are libycxx's `__guarded_io` and its ostream sentry (#2184).
// REQUIRES: linux
// PARITY: #1930
struct Problem {
  int code;
};
struct Counted {
  int* count;
  ~Counted() { ++*count; }
};

int destroyed = 0;
void fail(int code) { throw Problem{code}; }

int guarded(int code) {
  int seen = 0;
  Counted outside{&destroyed};
  try {
    Counted inside{&destroyed};
    fail(code);
    seen = 1;
  } catch (...) {
    seen = destroyed == 1 ? 2 : 3;  // `inside` is gone, `outside` is not
  }
  return seen;
}

int rethrown() {
  try {
    try {
      fail(2);
    } catch (...) {
      throw;
    }
  } catch (...) {
    return 3;
  }
  return 0;
}

// An exception from a handler leaves it, ending its catch, for the enclosing one.
int escaped() {
  try {
    try {
      fail(1);
    } catch (...) {
      fail(2);
    }
  } catch (...) {
    return 4;
  }
  return 0;
}

// A handler's own local is destroyed when an exception leaves it.
int handler_local() {
  int count = 0;
  try {
    try {
      fail(1);
    } catch (...) {
      Counted local{&count};
      fail(2);
    }
  } catch (...) {
    return count;
  }
  return 0;
}

// A try block in a handler, and one in a lambda.
int nested() {
  int seen = 0;
  try {
    fail(1);
  } catch (...) {
    try {
      fail(2);
    } catch (...) {
      seen = 7;
    }
  }
  auto inner = [&seen] {
    try {
      fail(3);
    } catch (...) {
      ++seen;
    }
  };
  inner();
  return seen;
}

// Throw-expressions in the try block itself, with nothing else to unwind (#2442), as
// libycxx's std::make_exception_ptr has them.
int thrown_here(int code) {
  try {
    throw Problem{code};
  } catch (...) {
    return code;
  }
  return 0;
}
int rethrown_here() {
  try {
    try {
      throw Problem{1};
    } catch (...) {
      throw;
    }
  } catch (...) {
    return 5;
  }
  return 0;
}
int copied(Problem p) noexcept {
  try {
    throw p;
  } catch (...) {
    return p.code;
  }
  return 0;
}

// A handler left by `return`, `break` and `continue`.
int left(int code) {
  int skipped = 0;
  for (int i = 0;; ++i) {
    try {
      if (i == 2) fail(code);
      if (i == 3) fail(0);
    } catch (...) {
      if (code == 1) return 10 + i;
      if (code == 2 && i == 2) {
        ++skipped;
        continue;
      }
      break;
    }
  }
  return 5 + skipped;
}

// A noexcept destructor's handler, as the ostream sentry's.
struct Sentry {
  int* flag;
  ~Sentry() {
    try {
      fail(1);
    } catch (...) {
      *flag = 6;
    }
  }
};

template <class F>
void guarded_io(F&& body, const bool& pass, int& state) {
  try {
    static_cast<F&&>(body)();
  } catch (...) {
    if (pass) throw;
    state |= 1;
  }
}

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  checks.fail_if("guarded", (guarded(1) != 2 || destroyed != 2) ? true : false);
  checks.fail_if("rethrown", (rethrown() != 3) ? true : false);
  checks.fail_if("escaped", (escaped() != 4) ? true : false);
  checks.fail_if("left", (left(1) != 12 || left(0) != 5 || left(2) != 6) ? true : false);
  checks.fail_if("handler-local", (handler_local() != 1) ? true : false);
  checks.fail_if("nested", (nested() != 8) ? true : false);
  checks.fail_if("thrown-here", (thrown_here(11) != 11 || rethrown_here() != 5 || copied(Problem{12}) != 12) ? true : false);
  int flag = 0;
  { Sentry s{&flag}; }
  checks.fail_if("flag", (flag != 6) ? true : false);
  int state = 0;
  bool pass = false;
  int calls = 0;
  guarded_io([&] { ++calls; fail(3); }, pass, state);
  checks.fail_if("state", (state != 1 || calls != 1) ? true : false);
  pass = true;
  try {
    guarded_io([] { fail(4); }, pass, state);
    return 7;
  } catch (...) {
  }
  guarded_io([&] { ++calls; }, pass, state);
  const int final_status = calls == 2 ? 0 : 8;
  checks.check("calls", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
