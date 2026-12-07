// [namespace.def.general]/2, /7–8: extend the namespace through the inline namespace set.
namespace api {
inline namespace v1 {
inline namespace v2 {
inline namespace cpo { inline constexpr int seed = 42; }
namespace chronology { inline constexpr int month = 7; }
}
}
inline namespace cpo {
using api::cpo::seed;
int read_seed() { return seed; }
}
}

namespace api::chronology {
using api::chronology::month;
int read_month() { return month; }
}

static_assert(api::seed == 42 && api::chronology::month == 7);
int main() {
  return api::v1::v2::cpo::read_seed() + api::v1::v2::chronology::read_month() != 49;
}
