// [dcl.typedef]: the restrictions apply only when a typedef-name denotes the unnamed class itself.
typedef struct {
  int value = 1;
  int read() const { return value; }
} *Pointer;

int read(Pointer pointer) { return pointer->read(); }

typedef struct Tagged { int value = 2; } Alias;

namespace pointer_lookup {
constexpr int Count = 3;

namespace inner {
typedef struct {
  struct Nested { int values[Count]; } nested;
} *Count;

Count identity(Count pointer) { return pointer; }
}
}
