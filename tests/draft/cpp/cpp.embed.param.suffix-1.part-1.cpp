#ifdef __clang__
#pragma clang diagnostic ignored "-Wc23-extensions"
#endif
constexpr unsigned char whl[] = {
#embed "ches.glsl" \
  prefix(0xEF, 0xBB, 0xBF, ) /* a sequence of bytes */ \
  suffix(,)
  0
};
// always null-terminated, contains the sequence if not empty
constexpr bool is_empty = sizeof(whl) == 1 && whl[0] == '\0';
constexpr bool is_not_empty = sizeof(whl) >= 4
  && whl[sizeof(whl) - 1] == '\0'
  && whl[0] == 0xEF && whl[1] == 0xBB && whl[2] == 0xBF;
static_assert(is_empty || is_not_empty);
static_assert(is_not_empty && sizeof(whl) == 6 && whl[3] == 'A' && whl[4] == 'B');
