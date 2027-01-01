// N3096 6.6 and 6.7.10. The index equals the number of elements.
struct Row { int a[3]; };
enum Index { I = 3 };
struct Row row = {.a[I] = I}; //! error:22
