// CHECKS: linked live-fixed moved inner-endpoint
#include "../coverage-checks.h"
// #285, spec-only. The object supplies cv to ordinary members, and reference members keep the declared type ([dcl.struct.bind]).
template<class Actual, class Expected>
constexpr bool same_type = false;

template<class Type>
constexpr bool same_type<Type, Type> = true;

struct Controls {
  int fixed;
  volatile short sensor;
  int& link;
  int&& endpoint;
};

struct MoveReference { int&& endpoint; };
struct MoveOuter { MoveReference inner; };

struct CopyReference {
  int&& endpoint;
  CopyReference(int&& value) : endpoint(static_cast<int&&>(value)) {}
  CopyReference(const CopyReference& other) : endpoint(static_cast<int&&>(other.endpoint)) {}
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int linked = 7;
  int end = 11;
  Controls controls{5, 13, linked, static_cast<int&&>(end)};
  const auto& [fixed, sensor, link, endpoint] = controls;
  static_assert(same_type<decltype(fixed), const int>);
  static_assert(same_type<decltype((fixed)), const int&>);
  static_assert(same_type<decltype(sensor), const volatile short>);
  static_assert(same_type<decltype((sensor)), const volatile short&>);
  static_assert(same_type<decltype(link), int&>);
  static_assert(same_type<decltype((link)), int&>);
  static_assert(same_type<decltype(endpoint), int&&>);
  static_assert(same_type<decltype((endpoint)), int&>);

  link = 17;
  endpoint = 19;
  checks.fail_if("linked", (linked != 17 || end != 19 || fixed != 5 || sensor != 13) ? true : false);

  volatile Controls live{23, 29, linked, static_cast<int&&>(end)};
  auto& [value, meter, attached, terminal] = live;
  static_assert(same_type<decltype(value), volatile int>);
  static_assert(same_type<decltype((value)), volatile int&>);
  static_assert(same_type<decltype(meter), volatile short>);
  static_assert(same_type<decltype(attached), int&>);
  static_assert(same_type<decltype(terminal), int&&>);
  value = 31;
  meter = 37;
  checks.fail_if("live-fixed", (live.fixed != 31 || live.sensor != 37 || attached != 17 || terminal != 19) ? true : false);

  MoveReference moving{static_cast<int&&>(end)};
  auto [moved] = static_cast<MoveReference&&>(moving);
  CopyReference copying(static_cast<int&&>(linked));
  auto [copied] = copying;
  checks.fail_if("moved", (&moved != &end || &copied != &linked) ? true : false);

  MoveOuter outer{{static_cast<int&&>(end)}};
  auto [inner] = static_cast<MoveOuter&&>(outer);
  checks.fail_if("inner-endpoint", (&inner.endpoint != &end) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
