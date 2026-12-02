// #1991, AAPCS64 and the Linux conventions for aarch64-linux-gnu: the predefined macros, fundamental types and va_list.
// FLAGS: --target=aarch64-unknown-linux-gnu
// XFAIL: gcc GCC selects its target without --target
// XFAIL: clang Clang's oracle here targets the host, not aarch64-linux-gnu

// Predefined macros (GCC's and Clang's aarch64-linux-gnu conventions).
#if !defined(__aarch64__) || !defined(__linux__) || !defined(__ELF__) || !defined(__LP64__) || !defined(__CHAR_UNSIGNED__)
#error missing aarch64-linux-gnu macro
#endif
#if defined(__x86_64__) || defined(__arm64__) || defined(__APPLE__)
#error foreign target macro defined
#endif
#define CAT(a, b) a##b
#define EXPAND_CAT(a, b) CAT(a, b)
int EXPAND_CAT(__USER_LABEL_PREFIX__, label_probe) = 0;  // prefix is empty
static_assert(&label_probe != nullptr);

// AAPCS64 fundamental types.
static_assert(char(-1) > 0);
static_assert(sizeof(wchar_t) == 4 && wchar_t(-1) > 0);
static_assert(sizeof(long double) == 16 && alignof(long double) == 16);
static_assert(__LDBL_MANT_DIG__ == 113 && __LDBL_MAX_EXP__ == 16384 && __LDBL_DIG__ == 33);
static_assert(sizeof(__int128) == 16 && alignof(__int128) == 16);
static_assert(sizeof(long) == 8 && sizeof(void*) == 8);

// AAPCS64 va_list.
static_assert(sizeof(__builtin_va_list) == 32 && alignof(__builtin_va_list) == 8);

// Type macros.
static_assert(__is_same(__SIZE_TYPE__, unsigned long));
static_assert(__is_same(__PTRDIFF_TYPE__, long));
static_assert(__is_same(__INT64_TYPE__, long));
static_assert(__is_same(__INTMAX_TYPE__, long));
static_assert(__is_same(__INTPTR_TYPE__, long));
static_assert(__is_same(__WINT_TYPE__, unsigned int));
static_assert(__is_same(__SIG_ATOMIC_TYPE__, int));
static_assert(__is_same(__CHAR16_TYPE__, unsigned short));
static_assert(__is_same(__CHAR32_TYPE__, unsigned int));

// Alignment and wchar_t range macros.
static_assert(__BIGGEST_ALIGNMENT__ == 16);
static_assert(__WCHAR_MAX__ == 0xffffffffU && __WCHAR_MIN__ == 0U);

int main() {}
