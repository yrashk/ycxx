// [class.temporary], [except.ctor]: conditional temporaries with destructors unwind properly
// whether an exception is thrown inside the arm or after joining in the same full-expression.
// REQUIRES: linux
// PARITY: #1930
int log_seq = 0;
int live = 0;

struct Boom {};

struct Guard {
  int id;
  Guard(int i) : id(i) { ++live; }
  ~Guard() {
    --live;
    log_seq = log_seq * 10 + id;
  }
};

bool use_and_maybe_throw(const Guard&, bool should_throw) {
  if (should_throw) throw Boom{};
  return true;
}

int main() {
  volatile bool vt = true;
  volatile bool vf = false;

  // Case 1: throw inside conditional arm after constructing Guard(1).
  log_seq = 0;
  bool caught = false;
  try {
    (void)(vf || use_and_maybe_throw(Guard(1), true));
  } catch (const Boom&) {
    caught = true;
  }
  if (!caught || log_seq != 1 || live != 0) return 1;

  // Case 2: Guard(2) constructed in first arm, then second arm throws -> Guard(2) destroyed.
  log_seq = 0;
  caught = false;
  try {
    (void)((vf || use_and_maybe_throw(Guard(2), false)) &&
           (vf || use_and_maybe_throw(Guard(3), true)));
  } catch (const Boom&) {
    caught = true;
  }
  if (!caught || log_seq != 32 || live != 0) return 2;

  // Case 3: first arm skipped, second arm throws -> only Guard(4) destroyed (not Guard(9)).
  log_seq = 0;
  caught = false;
  try {
    (void)((vt || use_and_maybe_throw(Guard(9), false)) &&
           (vf || use_and_maybe_throw(Guard(4), true)));
  } catch (const Boom&) {
    caught = true;
  }
  if (!caught || log_seq != 4 || live != 0) return 3;

  return 0;
}
