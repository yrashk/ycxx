// The lexical context of a default belongs to its declaration. These builtins
// instead use the invocation context when the argument is omitted.
#if !__has_builtin(__builtin_FILE) || !__has_builtin(__builtin_FUNCTION)
#error source text builtins must be advertised
#endif

constexpr bool equal(const char* left, const char* right) {
  while (*left != '\0' && *left == *right) {
    ++left;
    ++right;
  }
  return *left == *right;
}

#line 10 "declaration.cpp"
constexpr const char* file(const char* value = __builtin_FILE()) { return value; }
constexpr const char* function(const char* value = __builtin_FUNCTION()) { return value; }
constexpr const char* nested(const char* value = function()) { return value; }
static_assert(equal(__builtin_FILE(), "declaration.cpp"));
static_assert(equal(__builtin_FUNCTION(), ""));
static_assert(equal(function(), ""));

#line 40 "caller.cpp"
namespace caller {
struct Member {
  bool entry() const {
    return equal(__builtin_FUNCTION(), "entry") && equal(function(), "entry");
  }
  const char* location(const char* value = __builtin_FILE()) const { return value; }
};
}

bool split_file_locations() {
#line 10 "builtin.cpp"
  const char* direct = __builtin_FILE
#line 20 "builtin-open.cpp"
  ();
#line 30 "function.cpp"
  const char* ordinary = file
#line 40 "function-open.cpp"
  ();
#line 50 "receiver.cpp"
  const char* member = caller::Member{}.
#line 60 "member.cpp"
  location
#line 70 "member-open.cpp"
  ();
#if defined(EXPECT_GCC_SOURCE_FILE) || (defined(__GNUC__) && !defined(__clang__) && !defined(__ycxx__))
  return equal(direct, "builtin-open.cpp") && equal(ordinary, "function-open.cpp") && equal(member, "member-open.cpp");
#else
  return equal(direct, "builtin.cpp") && equal(ordinary, "function.cpp") && equal(member, "member.cpp");
#endif
}

#line 80 "caller.cpp"
int main() {
  if (!equal(file(), "caller.cpp") || !equal(nested(), "main")) return 1;
  if (!equal(file("supplied"), "supplied") || !caller::Member{}.entry()) return 2;
  if (!equal([] { return function(); }(), "operator()")) return 3;
  if (!equal([] { return __builtin_FUNCTION(); }(), "operator()")) return 4;
  if (!split_file_locations()) return 5;
}
