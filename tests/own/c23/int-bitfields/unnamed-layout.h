#include "unnamed.h"

enum { BoundaryNext = __builtin_offsetof(struct Boundary, next) };
enum { PaddingNext = __builtin_offsetof(struct Padding, next) };
enum { DividedNext = __builtin_offsetof(struct Divided, next) };

int boundary_offset(void) { return BoundaryNext; }
int padding_offset(void) { return PaddingNext; }
int divided_offset(void) { return DividedNext; }

// #4791, #307. GCC on arm64 Darwin follows AAPCS64 here.
// Choose expectations in the provider, which can differ from the
// compiler building the observer. Check exact sizes on both ABIs.
#if defined(__aarch64__) && (defined(__linux__) || (!defined(__clang__) && !defined(__ycxx__)))
#define EXPECT_SIZE(other, aapcs) aapcs
#else
#define EXPECT_SIZE(other, aapcs) other
#endif

int boundary_size_ok(void) { return sizeof(struct Boundary) == EXPECT_SIZE(5, 8); }
int padding_size_ok(void) { return sizeof(struct Padding) == EXPECT_SIZE(3, 4); }
unsigned long divided_size(void) { return sizeof(struct Divided); }
