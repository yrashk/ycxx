// N3096 6.6 and 6.7.10. The enumerator supplies both the index and the stored value.
// PEER: enum-observer.c
// EXIT: 0
struct Row { int a[3]; };
enum Index { I = 2 };
struct Row row = {.a[I] = I};
