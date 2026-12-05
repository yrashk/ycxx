// #2595: <regex> compiles. Its compiler's atoms declare `enum { … } kind = __chr;`, an unnamed
// enumeration with a declarator. Matching instantiates `is_trivially_copyable` of `sub_match`,
// which needs #218, so this test only builds a pattern.
#include <regex>

std::regex digits() { return std::regex("[0-9]+", std::regex_constants::ECMAScript); }
