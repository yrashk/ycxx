// CHECKS: s-light-go s-ticks s-light-go-2 m-value raw next sum
#include "../coverage-checks.h"
// δ s4 (#86): a traffic-light state machine: enums as struct members, parameters and return
// values, an enum nested in a class named as `Class::enumerator`, enums with a fixed
// underlying type ([dcl.enum], [class.mem], [basic.lookup.qual]).
// EXIT: 0
enum Light : unsigned char { stop, ready, go, caution };

struct Signal {
  enum Mode { automatic, manual };
  Light light;
  Mode mode;
  int ticks;
};

Light next(Light l) {
  if (l == stop) return ready;
  if (l == ready) return go;
  if (l == go) return caution;
  return stop;
}

void step(Signal* s) {
  if (s->mode == Signal::manual) return;
  s->light = next(s->light);
  s->ticks++;
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  Signal s = {stop, Signal::automatic, 0};
  for (int i = 0; i < 6; i++) step(&s);
  checks.fail_if("s-light-go", (s.light != go) ? true : false);
  checks.fail_if("s-ticks", (s.ticks != 6) ? true : false);
  s.mode = Signal::manual;
  step(&s);
  checks.fail_if("s-light-go-2", (s.light != go || s.ticks != 6) ? true : false);
  Signal::Mode m = s.mode;
  checks.fail_if("m-value", (m != Signal::manual) ? true : false);
  Light l = caution;
  unsigned char raw = l;
  checks.fail_if("raw", (raw != 3) ? true : false);
  checks.fail_if("next", (next(caution) != stop) ? true : false);
  Light lights[4] = {stop, ready, go, caution};
  int sum = 0;
  for (int i = 0; i < 4; i++) sum += lights[i];
  checks.fail_if("sum", (sum != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
