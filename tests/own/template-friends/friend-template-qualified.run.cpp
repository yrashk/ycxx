// CHECKS: read-api-value read-api-detail-value read-api-safe
#include "../coverage-checks.h"
// [dcl.meaning.general]/2 names an existing namespace template. [temp.friend]/4
// gives its specializations access to the class's private members.
namespace read_api {
template<class T> int value(T);
template<class T> int safe(T) noexcept;
template<class T> int possibly_throwing(T) noexcept(false);
namespace detail {
template<class T> int value(T);
}
}

namespace app {
class Counter {
    int value_ = 17;
    template<class T> friend int read_api::value(T);
    template<class T> friend int ::read_api::detail::value(T);
    template<class T> friend int read_api::safe(T) noexcept;
    template<class T> friend int read_api::possibly_throwing(T);
};
}

namespace read_api {
template<class T> int value(T offset) { return app::Counter{}.value_ + int(offset); }
template<class T> int safe(T) noexcept { return app::Counter{}.value_; }
template<class T> int possibly_throwing(T) { return app::Counter{}.value_; }
namespace detail {
template<class T> int value(T offset) { return app::Counter{}.value_ - int(offset); }
}
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    checks.fail_if("read-api-value", (read_api::value(3) != 20 || read_api::value(4L) != 21) ? true : false);
    checks.fail_if("read-api-detail-value", (read_api::detail::value(3) != 14 || read_api::detail::value(4L) != 13) ? true : false);
    checks.fail_if("read-api-safe", (read_api::safe(0) != 17 || read_api::possibly_throwing(0) != 17) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
