// [except.ctor]/2: cleanup continues with the live objects in the protected scope.
// XFAIL: ycxx@darwin-arm64 ycxx's own Mach-O link does not take handler LSDAs yet (#72).
int trace;

struct Guard {
  int digit;
  bool raises;

  ~Guard() noexcept(false) {
    trace = trace * 10 + digit;
    if (raises) throw digit;
  }
};

int forward_jump(int failing) {
  trace = 0;
  try {
    Guard outer{1, failing == 1};
    try {
      Guard inner{2, failing == 2};
      goto done;
    } catch (int code) {
      if (code != 2) return -1;
      trace = trace * 10 + 4;
    }
  } catch (int code) {
    if (code != 1) return -2;
    trace = trace * 10 + 3;
  }
done:
  return trace;
}

int siblings(bool throws) {
  trace = 0;
  try {
    Guard oldest{1, false};
    Guard middle{2, throws};
    Guard newest{3, false};
  } catch (int code) {
    if (code != 2) return -1;
    trace = trace * 10 + 4;
  }
  return trace;
}

int temporaries() {
  trace = 0;
  try {
    (void(Guard{1, false}), void(Guard{2, true}), void(Guard{3, false}));
  } catch (int code) {
    if (code != 2) return -1;
    trace = trace * 10 + 4;
  }
  return trace;
}

int array_elements() {
  trace = 0;
  try {
    Guard elements[3]{{1, false}, {2, true}, {3, false}};
  } catch (int code) {
    if (code != 2) return -1;
    trace = trace * 10 + 4;
  }
  return trace;
}

struct Members {
  Guard first, second, third;

  ~Members() noexcept(false) { trace = trace * 10 + 9; }
};

int members() {
  trace = 0;
  try {
    Members object{{1, false}, {2, true}, {3, false}};
  } catch (int code) {
    if (code != 2) return -1;
    trace = trace * 10 + 4;
  }
  return trace;
}

int main() {
  if (forward_jump(0) != 21 || forward_jump(1) != 213 || forward_jump(2) != 241) return 1;
  if (siblings(false) != 321 || siblings(true) != 3214) return 2;
  if (temporaries() != 3214) return 3;
  if (array_elements() != 3214) return 4;
  if (members() != 93214) return 5;
  return 0;
}
