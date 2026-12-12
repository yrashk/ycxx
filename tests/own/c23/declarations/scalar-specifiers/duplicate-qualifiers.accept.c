extern long volatile const unsigned const long volatile observation;

// Inspect the pointed-to type so lvalue conversion cannot remove the qualifiers.
static_assert(_Generic(&observation, unsigned long long const volatile *: 1, default: 0));
static_assert(_Generic(&observation, unsigned long long const *: 0, default: 1));
static_assert(_Generic(&observation, unsigned long long volatile *: 0, default: 1));
