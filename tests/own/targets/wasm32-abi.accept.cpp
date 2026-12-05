// #2549, WebAssembly ABI and conventions for wasm32-unknown-unknown: predefined macros, fundamental types, bit-fields, max_align_t, and va_list.
// FLAGS: --target=wasm32-unknown-unknown
// XFAIL: gcc GCC selects its target without --target

#include <stdarg.h>
#include <stddef.h>

#if !defined(__wasm) || !defined(__wasm__) || !defined(__wasm32) || !defined(__wasm32__) || \
    !defined(_ILP32) || !defined(__ILP32__) || !defined(_GNU_SOURCE) || !defined(__NO_MATH_ERRNO__)
#error missing wasm32-unknown-unknown macro
#endif
#if !defined(__wasm_bulk_memory__) || !defined(__wasm_bulk_memory_opt__) || !defined(__wasm_multivalue__) || \
    !defined(__wasm_mutable_globals__) || !defined(__wasm_nontrapping_fptoint__) || \
    !defined(__wasm_reference_types__) || !defined(__wasm_sign_ext__)
#error missing default WebAssembly feature macro
#endif
#if defined(__wasm64) || defined(__wasm64__) || defined(_LP64) || defined(__LP64__) || \
    defined(__wasi__) || defined(__wasip1__) || defined(__x86_64__) || defined(__aarch64__) || \
    defined(__linux__) || defined(__APPLE__) || defined(__ELF__) || defined(__STDCPP_THREADS__) || \
    defined(__CHAR_UNSIGNED__) || defined(__WINT_UNSIGNED__) || defined(__FLT16_MANT_DIG__)
#error foreign or unsupported macro defined
#endif
#define CAT(a, b) a##b
#define EXPAND_CAT(a, b) CAT(a, b)
int EXPAND_CAT(__USER_LABEL_PREFIX__, label_probe) = 0;  // prefix is empty
static_assert(sizeof(label_probe) == sizeof(int));

// Fundamental types (ILP32, signed char/wchar_t, binary128 long double).
static_assert(char(-1) < 0);
static_assert(sizeof(wchar_t) == 4 && wchar_t(-1) < 0);
static_assert(sizeof(long) == 4 && alignof(long) == 4);
static_assert(sizeof(void*) == 4 && alignof(void*) == 4);
static_assert(sizeof(decltype(nullptr)) == 4 && alignof(decltype(nullptr)) == 4);
static_assert(sizeof(long long) == 8 && alignof(long long) == 8);
static_assert(sizeof(long double) == 16 && alignof(long double) == 16);
static_assert(__LDBL_MANT_DIG__ == 113 && __LDBL_MAX_EXP__ == 16384 && __LDBL_DIG__ == 33);
static_assert(sizeof(__int128) == 16 && alignof(__int128) == 16);

// Resource headers: max_align_t and va_list.
static_assert(sizeof(max_align_t) == 32 && alignof(max_align_t) == 16);
static_assert(__is_same(size_t, unsigned long));
static_assert(__is_same(ptrdiff_t, long));
static_assert(__is_same(__builtin_va_list, void*));
static_assert(__is_same(va_list, void*));
static_assert(sizeof(va_list) == 4 && alignof(va_list) == 4);

long double read_quad(int n, ...) {
  va_list ap;
  va_start(ap, n);
  long double value = va_arg(ap, long double);
  va_end(ap);
  return value;
}

// Type macros.
static_assert(__is_same(__SIZE_TYPE__, unsigned long));
static_assert(__is_same(__PTRDIFF_TYPE__, long));
static_assert(__is_same(__INT64_TYPE__, long long));
static_assert(__is_same(__INTMAX_TYPE__, long long));
static_assert(__is_same(__INTPTR_TYPE__, long));
static_assert(__is_same(__WINT_TYPE__, int));
static_assert(__is_same(__SIG_ATOMIC_TYPE__, long));
static_assert(__is_same(__CHAR16_TYPE__, unsigned short));
static_assert(__is_same(__CHAR32_TYPE__, unsigned int));

// Alignment, limits, and lock-free GNU atomics.
static_assert(__BIGGEST_ALIGNMENT__ == 16);
static_assert(__STDCPP_DEFAULT_NEW_ALIGNMENT__ == 16UL);
static_assert(__WCHAR_MAX__ == 2147483647 && __WCHAR_MIN__ == (-2147483647 - 1));
static_assert(__GCC_ATOMIC_BOOL_LOCK_FREE == 2 && __GCC_ATOMIC_CHAR_LOCK_FREE == 2 &&
              __GCC_ATOMIC_SHORT_LOCK_FREE == 2 && __GCC_ATOMIC_INT_LOCK_FREE == 2 &&
              __GCC_ATOMIC_LONG_LOCK_FREE == 2 && __GCC_ATOMIC_LLONG_LOCK_FREE == 2 &&
              __GCC_ATOMIC_POINTER_LOCK_FREE == 2);
static_assert(__atomic_always_lock_free(1, nullptr) && __atomic_always_lock_free(2, nullptr) &&
              __atomic_always_lock_free(4, nullptr) && __atomic_always_lock_free(8, nullptr));

// Plain bit-fields are signed ([conv.prom]: signed int:32 promotes to int, not unsigned int);
// unnamed bit-fields do not raise record alignment.
struct SignedBits {
  int i : 32;
  long long ll : 64;
};
static_assert(__is_same(decltype(+SignedBits{}.i), int));
static_assert(__is_same(decltype(+SignedBits{}.ll), long long));

struct UnnamedNonZero {
  char a;
  int : 5;
  char b;
};
static_assert(sizeof(UnnamedNonZero) == 3 && alignof(UnnamedNonZero) == 1);

struct UnnamedZero {
  char a;
  int : 0;
  char b;
};
static_assert(sizeof(UnnamedZero) == 5 && alignof(UnnamedZero) == 1);

// Member pointers.
struct S {
  int x;
  void f();
};
static_assert(sizeof(int S::*) == 4 && alignof(int S::*) == 4);
static_assert(sizeof(void (S::*)()) == 8 && alignof(void (S::*)()) == 4);

// [dcl.enum]/7 on ILP32: 33..64-bit unscoped enumerations choose long long / unsigned long long.
enum E_u64 { a4 = 0x100000000LL };
enum E_s64 { a5 = -1, b5 = 0x80000000u };
enum E_s64_big { a6 = -1, b6 = 0x7fffffffffffffffLL };
enum E_u64_max { a7 = 0xffffffffffffffffULL };
static_assert(sizeof(E_u64) == 8 && __is_same(__underlying_type(E_u64), unsigned long long));
static_assert(__is_same(decltype(+a4), long long));
static_assert(sizeof(E_s64) == 8 && __is_same(__underlying_type(E_s64), long long));
static_assert(__is_same(decltype(+a5), long long));
static_assert(sizeof(E_s64_big) == 8 && __is_same(__underlying_type(E_s64_big), long long));
static_assert(sizeof(E_u64_max) == 8 && __is_same(__underlying_type(E_u64_max), unsigned long long));
static_assert(__is_same(decltype(+a7), unsigned long long));

// [expr.reinterpret.cast]/4-5 on ILP32: pointers convert to/from 32-bit and wider integers.
int ptr_to_i32(void* p) { return reinterpret_cast<int>(p); }
long long ptr_to_i64(void* p) { return reinterpret_cast<long long>(p); }
unsigned long long ptr_to_u64(void* p) { return reinterpret_cast<unsigned long long>(p); }
__int128 ptr_to_i128(void* p) { return reinterpret_cast<__int128>(p); }
void* i32_to_ptr(int v) { return reinterpret_cast<void*>(v); }
void* i64_to_ptr(long long v) { return reinterpret_cast<void*>(v); }
void* u64_to_ptr(unsigned long long v) { return reinterpret_cast<void*>(v); }

int main() {}
