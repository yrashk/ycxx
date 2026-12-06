// CHECKS: a-width b-width c-depth w-cfg-width v-cfg-width d-depth
#include "../coverage-checks.h"
// δ s1 (#86): designated initializers, in declaration order, with omitted members zero or
// taking their default member initializer, nested designated lists ([dcl.init.aggr]).
// EXIT: 0
struct Config {
  int width;
  int height;
  int depth = 8;
  bool verbose;
};

struct Window { Config cfg; int id; };

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  Config a{.width = 640, .height = 480};
  checks.fail_if("a-width", (a.width != 640 || a.height != 480 || a.depth != 8 || a.verbose) ? true : false);
  Config b = {.height = 2, .verbose = true};
  checks.fail_if("b-width", (b.width != 0 || b.height != 2 || b.depth != 8 || !b.verbose) ? true : false);
  Config c{.width = 1, .depth = 24};
  checks.fail_if("c-depth", (c.depth != 24 || c.height != 0) ? true : false);
  Window w{.cfg = {.width = 3}, .id = 7};
  checks.fail_if("w-cfg-width", (w.cfg.width != 3 || w.cfg.depth != 8 || w.id != 7) ? true : false);
  Window v{.id = 9};
  checks.fail_if("v-cfg-width", (v.cfg.width != 0 || v.cfg.depth != 8 || v.id != 9) ? true : false);
  Config d{.depth{4}};
  checks.fail_if("d-depth", (d.depth != 4 || d.width != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
