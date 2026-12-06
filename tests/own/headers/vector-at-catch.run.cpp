// CHECKS: at base root
#include "../coverage-checks.h"
// #2454: the std::out_of_range that vector::at throws from libycxx's runtime
// ([sequence.reqmts]) is caught by its own class, and by its bases std::logic_error and
// std::exception ([except.handle]/3), with what() read through the handler's reference.
// REQUIRES: linux
// PARITY: #1930
#include <stdexcept>
#include <vector>

int at(const std::vector<int>& v, unsigned i) {
  try {
    return v.at(i);
  } catch (const std::out_of_range& e) {
    return e.what()[0] != '\0' ? -1 : -2;
  }
}

int base(const std::vector<int>& v, unsigned i) {
  try {
    return v.at(i);
  } catch (const std::invalid_argument&) {
    return -3;
  } catch (const std::logic_error& e) {
    return e.what()[0] != '\0' ? -4 : -5;
  }
}

int root(const std::vector<int>& v, unsigned i) {
  try {
    return v.at(i);
  } catch (std::exception& e) {
    return -6;
  }
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks, int argc, char**) {
  std::vector<int> v{1, 2, 3};
  const unsigned past = static_cast<unsigned>(argc) + 6;
  checks.fail_if("at", (at(v, 1) != 2 || at(v, past) != -1) ? true : false);
  checks.fail_if("base", (base(v, past) != -4) ? true : false);
  checks.fail_if("root", (root(v, past) != -6) ? true : false);
  return 0;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
