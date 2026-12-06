// CHECKS: spelling-size spelling-data-4 spelling-data-5
#include "../coverage-checks.h"
// [lex.ext], [over.literal]: the operator receives the string and its code-unit count (#2202).
using Size = decltype(sizeof 0);
struct Text { const char* data; Size size; };

namespace literals {
constexpr Text operator""_text(const char* data, Size size) { return {data, size}; }
constexpr Size operator""_length(const char8_t*, Size size) { return size; }
constexpr Size operator""_length(const char16_t*, Size size) { return size; }
constexpr Size operator""_length(const char32_t*, Size size) { return size; }
constexpr Size operator""_length(const wchar_t*, Size size) { return size; }
template<char...> int operator""_length();
}

using literals::operator""_text;
using literals::operator""_length;

struct Keyword { Text spelling; int kind; };
inline constexpr Keyword keywords[] = {{"let"_text, 1}, {"while"_text, 2}};

static_assert(""_text.size == 0);
static_assert("a\0b"_text.size == 3);
static_assert("a\0b"_text.data[1] == 0);
static_assert(("ab" "cd"_text).size == 4);
static_assert((R"(\n)"_text).size == 2);
static_assert(u8"\U0001F600"_length == 4);
static_assert(u"\U0001F600"_length == 2);
static_assert(U"\U0001F600"_length == 1);
static_assert(L"xy"_length == 2);

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    const Text& spelling = keywords[1].spelling;
    checks.check("spelling-size", bool(spelling.size == 5));
    checks.check("spelling-data-4", bool(spelling.data[4] == 'e'));
    checks.check("spelling-data-5", bool(spelling.data[5] == 0));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
