// #2595: <regex> compiles. Its compiler's atoms declare `enum { … } kind = __chr;`, an unnamed
// enumeration with a declarator. regex-match.run.cpp runs matching.
#include <regex>

std::regex digits() { return std::regex("[0-9]+", std::regex_constants::ECMAScript); }
