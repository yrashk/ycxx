// [lex.ext]: a raw form conflicts with a numeric literal operator template.
// XFAIL: gcc accepts a set containing both a raw literal operator and a numeric literal operator template.
namespace Raw { int operator""_either(const char*); }
namespace Pack { template<char...> int operator""_either(); }
using namespace Raw;
using namespace Pack;

int conflicting_integer_operators() { return 12_either; } //! error
int conflicting_floating_operators() { return 1.2_either; } //! error
