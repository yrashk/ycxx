// [bit.cast]/3 (#328): a `__builtin_bit_cast` whose source is a pointer is not a constant
// expression, in GCC 16.2 and Clang 23.1.5 too. Keep the cast and the required evaluation on one
// diagnostic line.
int object;
constexpr unsigned long long address() { return __builtin_bit_cast(unsigned long long, &object); } static_assert(address() != 0); //! error
