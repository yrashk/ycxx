#include <ycxx/ownership/variant.hpp>

namespace ownership = ycxx::ownership;
struct RiskyAlternative {
  RiskyAlternative() = default;
#if THROWING_TRANSFER
  RiskyAlternative(RiskyAlternative&&) noexcept(false) {}
#else
  RiskyAlternative(RiskyAlternative&&) noexcept = default;
#endif
#if THROWING_DESTRUCTOR
  ~RiskyAlternative() noexcept(false) {}
#endif
};

void select() {
#if SELECT_FIRST
  RiskyAlternative value;
  ownership::variant<RiskyAlternative, int> choice(ownership::first_t{}, static_cast<RiskyAlternative&&>(value));
#elif SELECT_SECOND
  RiskyAlternative value;
  ownership::variant<int, RiskyAlternative> choice(ownership::second_t{}, static_cast<RiskyAlternative&&>(value));
#else
  ownership::variant<int, RiskyAlternative> first(ownership::first_t{}, 1);
  ownership::variant<RiskyAlternative, int> second(ownership::second_t{}, 2);
#endif
}
