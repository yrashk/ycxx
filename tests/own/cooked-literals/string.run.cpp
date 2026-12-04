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

int main() {
    const Text& spelling = keywords[1].spelling;
    return spelling.size == 5 && spelling.data[4] == 'e' && spelling.data[5] == 0 ? 0 : 1;
}
