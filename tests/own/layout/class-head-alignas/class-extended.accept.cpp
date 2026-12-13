// [dcl.align], [basic.align] Class-head alignment above 16 bytes, a new-extended alignment
// ([basic.align]/3): the class takes the alignment, its size is a multiple of it, and an
// enclosing class, a derived class and an array follow it (#2149).
struct alignas(32) Pair { long value; };
struct alignas(64) Line { double value; };
struct alignas(128) Wide { char value; };
struct Gnu { char value; } __attribute__((aligned(64)));
struct __attribute__((aligned(32))) Leading { int value; };

struct Holder {
  char lead;
  Line line;
  char tail;
};
struct Derived : Pair {
  char extra;
};

static_assert(alignof(Pair) == 32 && sizeof(Pair) == 32);
static_assert(alignof(Line) == 64 && sizeof(Line) == 64);
static_assert(alignof(Wide) == 128 && sizeof(Wide) == 128);
static_assert(alignof(Gnu) == 64 && sizeof(Gnu) == 64);
static_assert(alignof(Leading) == 32 && sizeof(Leading) == 32);
static_assert(alignof(Pair[3]) == 32 && sizeof(Pair[3]) == 96);
static_assert(alignof(Holder) == 64 && sizeof(Holder) == 192);
static_assert(__builtin_offsetof(Holder, line) == 64 && __builtin_offsetof(Holder, tail) == 128);
static_assert(alignof(Derived) == 32 && sizeof(Derived) == 64);
static_assert(__STDCPP_DEFAULT_NEW_ALIGNMENT__ < alignof(Pair));

int block_scope() {
  struct alignas(64) Local { char c[3]; };
  static_assert(alignof(Local) == 64 && sizeof(Local) == 64);
  return 0;
}
