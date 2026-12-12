// FLAGS: --target=wasm32-wasip1
// XFAIL: gcc GCC selects its target without --target
// WASI C header compatibility forms and frontend fixes (#2548, #2816):
// 1. __need_wint_t partial inclusion of <stddef.h>
// 2. Parenthesized declarators after typedef'd return types (namespace, extern "C", class member)
// 3. __has_cpp_attribute(__gnu__::__may_alias__) and __builtin_bswap16/32/64
// 4. Declaration-part dependent call ADL in member type alias ([temp.dep.candidate])
// 5. Implicit constexpr default constructor on non-aggregate class with protected member

#define __need_wint_t
#include <stddef.h>
#ifdef __need_wint_t
#error __need_wint_t must be undefined by <stddef.h>
#endif
static_assert(sizeof(wint_t) == 4);

#include <stddef.h>
static_assert(sizeof(max_align_t) == 32 && alignof(max_align_t) == 16);

#if __has_cpp_attribute(__gnu__::__may_alias__) != 1
#error expected __has_cpp_attribute(__gnu__::__may_alias__) == 1
#endif
#if __has_cpp_attribute(gnu::may_alias) != 1
#error expected __has_cpp_attribute(gnu::may_alias) == 1
#endif
static_assert(__has_builtin(__builtin_bswap16) == 1);
static_assert(__has_builtin(__builtin_bswap32) == 1);
static_assert(__has_builtin(__builtin_bswap64) == 1);
static_assert(__has_builtin(__builtin_source_location) == 1);
static_assert(__builtin_bswap16(0x1234u) == 0x3412u);
static_assert(__builtin_bswap32(0x12345678u) == 0x78563412u);
static_assert(__builtin_bswap64(0x0123456789abcdefULL) == 0xefcdab8967452301ULL);

// Parenthesized declarators after typedef'd return types at namespace scope and inside extern "C".
typedef long wasi_ssize_t;
typedef wasi_ssize_t (wasi_cookie_read_t)(void*, char*, size_t);
typedef wasi_ssize_t (wasi_cookie_write_t)(void*, const char*, size_t);
typedef struct wasi_cookie_funcs {
  wasi_cookie_read_t* read;
  wasi_cookie_write_t* write;
} wasi_cookie_funcs_t;
extern "C" {
typedef wasi_ssize_t (wasi_ext_fn_t)(int);
wasi_ssize_t (*wasi_ext_fp)(int);
}
typedef wasi_ssize_t (wasi_ns_arr_t)[4];
wasi_ns_arr_t wasi_ns_arr = {1, 2, 3, 4};

// Same forms inside a class definition followed by constructors, fields, and methods.
struct MemberCheck {
  typedef wasi_ssize_t (mem_fn_t)(int);
  mem_fn_t* fp = nullptr;
  typedef wasi_ssize_t (mem_arr_t)[2];
  mem_arr_t mem_arr = {5, 6};
  MemberCheck() = default;
  int after_field = 7;
  int after_method() const { return after_field; }
};

// Declaration-part dependent call ADL in a class template member alias ([temp.dep.candidate]).
namespace adl_cpo {
void custom_move() = delete;
template <class T>
struct MoveResult {
  using type = decltype(custom_move(*static_cast<T*>(nullptr)));
};
}  // namespace adl_cpo
namespace adl_user {
struct Item {
  friend int custom_move(Item&) { return 1; }
};
}  // namespace adl_user
static_assert(__is_same(adl_cpo::MoveResult<adl_user::Item>::type, int));

// Non-aggregate class with protected member and implicit constexpr default constructor.
struct Spec {
  char fill[4] = {' '};
  int width = 0;
};
class BaseFmt {
 protected:
  Spec spec_;
 public:
  constexpr int width() const { return spec_.width; }
};
struct IntFmt : BaseFmt {};
consteval int check_fmt() {
  IntFmt f;
  return f.width();
}
static_assert(check_fmt() == 0);
