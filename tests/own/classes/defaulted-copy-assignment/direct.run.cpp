// CHECKS: result destination-first middle-first source-first destination-second marked-result
#include "../../coverage-checks.h"
// STDOUT: copied fields and chained destination
// [class.copy.assign], [dcl.fct.def.default]
extern "C" int puts(const char*);

struct Plain {
    int first;
    int second;
    Plain& operator=(const Plain&) = default;
};

struct Marked {
    int value;
    constexpr Marked& operator=(const Marked&) = default;
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
    const Plain source{7, -4};
    Plain middle{1, 2};
    Plain destination{3, 5};

    Plain& result = destination = middle = source;
    checks.fail_if("result", (&result != &destination) ? true : false);
    checks.fail_if("destination-first", (destination.first != 7 || destination.second != -4) ? true : false);
    checks.fail_if("middle-first", (middle.first != 7 || middle.second != -4) ? true : false);
    checks.fail_if("source-first", (source.first != 7 || source.second != -4) ? true : false);

    result.second = 9;
    checks.fail_if("destination-second", (destination.second != 9 || middle.second != -4) ? true : false);

    const Marked marked_source{42};
    Marked marked_destination{0};
    Marked& marked_result = marked_destination = marked_source;
    checks.fail_if("marked-result", (&marked_result != &marked_destination || marked_destination.value != 42) ? true : false);

    puts("copied fields and chained destination");
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
