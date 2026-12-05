// [temp.constr.fold]: conjunction and binary disjunction use the correct empty-pack identities.
template<bool... Values> requires (Values && ...)
constexpr int all() { return 1; }
template<bool... Values>
constexpr int all() { return 0; }

template<bool... Values> requires (false || ... || Values)
constexpr int any() { return 1; }
template<bool... Values>
constexpr int any() { return 0; }

static_assert(all<>());
static_assert(all<true, true>());
static_assert(!all<true, false>());
static_assert(!any<>());
static_assert(!any<false, false>());
static_assert(any<false, true>());

int main() { return all<true, true>() == any<false, true>() ? 0 : 1; }
