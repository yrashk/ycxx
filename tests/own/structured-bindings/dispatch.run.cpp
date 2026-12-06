// CHECKS: first values-1 tag tag-19 crate-bins-2 level weight
#include "../coverage-checks.h"
// #285, spec-only. Array and class member bindings share the syntax. Incomplete or empty tuple_size leaves member binding ([dcl.struct.bind]).
struct Crate {
  int tag;
  unsigned bins[3];
  char mark;
};

struct Shelf {
  int level;
};

struct Parcel {
  int weight;
};

namespace std {
template<class T> struct tuple_size;
template<> struct tuple_size<Crate> {};
template<> struct tuple_size<Shelf>;
template<> struct tuple_size<Parcel> { static constexpr unsigned value = 1; };
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  unsigned values[3]{7, 11, 13};
  auto& [first, middle, last] = values;
  checks.fail_if("first", (&first != &values[0] || &middle != &values[1] || &last != &values[2]) ? true : false);
  middle = 17;
  checks.fail_if("values-1", (values[1] != 17) ? true : false);

  Crate crate{19, {23, 29, 31}, 'q'};
  auto& [tag, bins, mark] = crate;
  if (checks.fail_if("tag", (&tag != &crate.tag || &bins != &crate.bins || &mark != &crate.mark) ? true : false))
    return 3;
  checks.fail_if("tag-19", (tag != 19 || bins[0] != 23 || bins[1] != 29 || bins[2] != 31 || mark != 'q') ? true : false);
  bins[2] = 37;
  checks.fail_if("crate-bins-2", (crate.bins[2] != 37) ? true : false);

  Shelf shelf{41};
  auto& [level] = shelf;
  checks.fail_if("level", (&level != &shelf.level || level != 41) ? true : false);

  Parcel parcel{43};
  const auto& [weight] = parcel;
  checks.fail_if("weight", (&weight != &parcel.weight || weight != 43) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
